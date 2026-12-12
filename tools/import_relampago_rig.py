"""Bake the supplied Relampago rig, costume, and selected clips for the N64 build."""

import argparse
from functools import lru_cache
import math
from pathlib import Path

import numpy as np
from PIL import Image

from import_relampago import Model, cross_normals


CLIPS = ("Guard", "Jab", "ClinchPull", "Recoil", "Victory")
JOINTS = (
    "Root", "Pelvis", "Spine", "Head", "UpperArm.R", "Forearm.R", "Hand.R",
    "UpperArm.L", "Forearm.L", "Hand.L", "Thigh.R", "Shin.R", "Foot.R",
    "Thigh.L", "Shin.L", "Foot.L",
)
SAMPLE_RATE = 18
FIXED = 4096
# Blender's +Z forward and X lateral become +X forward and -Z lateral.
TO_GAME = np.array(((0,0,.280,0), (0,.280,0,0), (-.280,0,0,0), (0,0,0,1)))
TO_SOURCE = np.linalg.inv(TO_GAME)
TOKENS = {"Guard": "GUARD", "Jab": "JAB", "ClinchPull": "CLINCH", "Recoil": "RECOIL", "Victory": "VICTORY"}


def rgba(rgb):
    return np.rint(np.where(rgb <= .0031308, rgb * 12.92, 1.055 * rgb ** (1 / 2.4) - .055) * 255).astype(int)


def trs(translation, rotation, scale):
    x, y, z, w = rotation / np.linalg.norm(rotation)
    matrix = np.eye(4)
    matrix[:3, :3] = np.array((
        (1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)),
        (2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)),
        (2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)),
    )) * scale
    matrix[:3, 3] = translation
    return matrix


def sample(times, values, time, rotation, stepped):
    if len(times) == 1 or time <= times[0]:
        return values[0]
    if time >= times[-1]:
        return values[-1]
    i = np.searchsorted(times, time, side="right")-1
    if stepped:
        return values[i]
    mix = (time-times[i])/(times[i+1]-times[i])
    a, b = values[i], values[i+1]
    if rotation:
        dot = np.dot(a, b)
        if dot < 0:
            b, dot = -b, -dot
        if dot < .999:
            angle = math.acos(np.clip(dot, -1, 1))
            return (math.sin((1-mix)*angle)*a + math.sin(mix*angle)*b) / math.sin(angle)
    return a+(b-a)*mix


def quantize(values, scale):
    rounded = np.rint(values*scale)
    if np.any(rounded < -32768) or np.any(rounded > 32767):
        raise ValueError("A baked position or animation matrix exceeds the fixed-point range")
    return rounded.astype(int)


class Rig:
    def __init__(self, source):
        self.model = Model(source)
        self.doc = self.model.doc
        self.nodes = self.doc["nodes"]
        (mesh_node,) = [n for n in self.nodes if "skin" in n]
        self.mesh = self.doc["meshes"][mesh_node["mesh"]]
        skin = self.doc["skins"][mesh_node["skin"]]
        original = skin["joints"]
        by_name = {self.nodes[node]["name"]: i for i, node in enumerate(original)}
        order = [by_name[name] for name in JOINTS]
        self.joints = [original[i] for i in order]
        self.bone_index = np.argsort(order)
        accessor = self.model.accessor
        self.inverse = accessor(skin["inverseBindMatrices"], "MAT4").reshape(-1,4,4).transpose(0,2,1)[order]
        self.bind_centers = (TO_GAME @ np.linalg.inv(self.inverse))[:, :3, 3]
        self.parents = {child: i for i, node in enumerate(self.nodes) for child in node.get("children", [])}
        self.rest = [{k: np.array(node.get(k, default)) for k, default in (
            ("translation", [0,0,0]), ("rotation", [0,0,0,1]), ("scale", [1,1,1]))}
            for node in self.nodes]
        if any("matrix" in node for node in self.nodes):
            raise ValueError("Export the rig with separate translation, rotation, and scale")
        self.parts = [self.geometry(part) for part in self.mesh["primitives"]]
        self.soles = self.feet()

    def geometry(self, part):
        get = self.model.accessor
        attributes = part["attributes"]
        if part.get("mode", 4) != 4:
            raise ValueError("The rig must use triangles")
        source = get(attributes["POSITION"], "VEC3")
        faces = get(part["indices"], "SCALAR").reshape(-1,3)
        source_bones = get(attributes["JOINTS_0"], "VEC4")
        weights = get(attributes["WEIGHTS_0"], "VEC4")
        if np.any(np.count_nonzero(weights > 1e-5, axis=1) != 1):
            raise ValueError("The Relampago export is expected to have one rigid bone per vertex")
        joint = self.bone_index[source_bones[np.arange(len(source)), np.argmax(weights, axis=1)]]
        points = source @ TO_GAME[:3,:3].T

        # Weld equal positions on the same bone and within the same material.
        # Retain the artist's separate mask, fabric and leather color boundaries.
        keys = np.column_stack((np.round(points, 5), joint))
        _, first, mapping = np.unique(keys, axis=0, return_index=True, return_inverse=True)
        points, joint, faces = points[first], joint[first], mapping[faces]
        normals = np.zeros_like(points)
        area = cross_normals(points, faces)
        for end in range(3):
            np.add.at(normals, faces[:,end], area)
        normals /= np.maximum(1e-9,np.linalg.norm(normals,axis=1))[:,None]
        material = self.doc["materials"][part["material"]]["pbrMetallicRoughness"]
        color = np.array(material["baseColorFactor"][:3])
        return points, faces, joint, normals, color

    def feet(self):
        result = []
        for i in (JOINTS.index("Foot.R"), JOINTS.index("Foot.L")):
            points = np.vstack([part[0][part[2] == i] for part in self.parts])
            result.append((i, points[points[:,1] < .038]))
        return result

    def frame(self, tracks, time):
        @lru_cache(maxsize=None)
        def pose(node):
            values = self.rest[node].copy()
            for path, (times, keys, stepped) in tracks.get(node, {}).items():
                values[path] = sample(times, keys, time, path == "rotation", stepped)
            local = trs(values["translation"], values["rotation"], values["scale"])
            return pose(self.parents[node]) @ local if node in self.parents else local

        world = np.array([pose(joint) for joint in self.joints])
        matrices = TO_GAME @ world @ self.inverse @ TO_SOURCE
        # Keep the playable actor at its match position and keep the boots above the canvas.
        matrices[:, (0,2), 3] -= matrices[0, (0,2), 3]
        ground = min(np.min(points@matrices[i,1,:3]+matrices[i,1,3]) for i,points in self.soles)
        matrices[:, 1, 3] -= min(ground, 0)
        return matrices[:, :3, :4]

    def animation(self, name):
        get = self.model.accessor
        sequence, = [a for a in self.doc["animations"] if a.get("name") == name]
        tracks = {}
        last = 0
        for channel in sequence["channels"]:
            source = sequence["samplers"][channel["sampler"]]
            mode = source.get("interpolation", "LINEAR")
            if mode not in ("LINEAR", "STEP"):
                raise ValueError(f"{name} uses unsupported glTF interpolation {mode}")
            node, path = channel["target"]["node"], channel["target"]["path"]
            times = get(source["input"], "SCALAR").reshape(-1)
            values = get(source["output"], "VEC4" if path == "rotation" else "VEC3")
            tracks.setdefault(node, {})[path] = (times, values, mode == "STEP")
            last = max(last, times[-1])
        return [self.frame(tracks, t) for t in np.linspace(0,last,math.ceil(last*SAMPLE_RATE)+1)]


def initializer(values):
    return "{" + ",".join(map(str,values)) + "}"


def write_model(rig, output):
    lines = ["/* Generated from the supplied Relampago-Rigged GLB by tools/import_relampago_rig.py. */", ""]
    lines.append("static const int16_t relampago_bind_centers[][3] = {")
    lines += ["    "+initializer(center)+"," for center in quantize(rig.bind_centers,FIXED)]
    lines += ["};", ""]
    groups = ["static const RigPart relampago_parts[] = {"]
    for i,(points, faces, joint, normals, color) in enumerate(rig.parts):
        verts = np.column_stack((quantize(points,FIXED), np.rint(normals*127).astype(int), joint))
        lines.append(f"static const RigVertex skin_{i}[] = {{")
        lines += ["    " + initializer(row) + "," for row in verts]
        lines += ["};",f"static const RigTriangle faces_{i}[] = {{"]
        lines += ["    " + initializer(row) + "," for row in faces]
        lines += ["};", ""]
        color = initializer([*rgba(color),255])
        groups.append(f"    {{skin_{i}, faces_{i}, COUNT(skin_{i}), COUNT(faces_{i}), {color}}},")
    lines += groups + ["};", f"enum {{ RIG_MAX_VERTICES = {max(len(p[0]) for p in rig.parts)} }};", ""]
    clips = ["static const RigClip relampago_clips[] = {"]
    for name in CLIPS:
        frames = quantize(np.asarray(rig.animation(name)),FIXED)
        token = TOKENS[name]
        field = "clip_"+token.lower()
        lines.append(f"static const int16_t {field}[][RIG_BONES][12] = {{")
        for frame in frames:
            lines += ["    {"] + ["        " + initializer(bone.ravel()) + "," for bone in frame] + ["    },"]
        lines += ["};", ""]
        clips.append(f"    [RELAMPAGO_{token}] = {{{field}, COUNT({field})}},")
    lines += clips + ["};"]
    output.write_text("\n".join(lines)+"\n",encoding="utf-8",newline="\n")


def portrait(rig, target):
    side=96
    pixel=np.zeros((side,side,3),dtype=np.uint8)
    pixel[:,:,:]=(24,22,35)
    depth=np.full((side,side),-np.inf)
    horizontal=np.array([.19,0,.982])
    front=np.array([.982,0,-.19])
    for points, faces, _, normals, color in rig.parts:
        screen=np.column_stack((side*.5+(points@horizontal)*186, side*.54-(points[:,1]-1.70)*186))
        depths=points@front
        light=.58+.46*np.maximum(0,normals@np.array([.78,.60,-.18]))
        for face in faces:
            a,b,c=screen[face]
            low=np.maximum(0,np.floor(np.min((a,b,c),axis=0)).astype(int))
            high=np.minimum(side,np.ceil(np.max((a,b,c),axis=0)).astype(int)+1)
            x0,y0=low
            x1,y1=high
            if x0>=x1 or y0>=y1:
                continue
            u,v=b-a,c-a
            area=u[0]*v[1]-u[1]*v[0]
            if abs(area)<1e-5:
                continue
            y,x=np.ogrid[y0+.5:y1+.5,x0+.5:x1+.5]
            beta=((x-a[0])*v[1]-(y-a[1])*v[0])/area
            gamma=(u[0]*(y-a[1])-u[1]*(x-a[0]))/area
            alpha=1-beta-gamma
            z=alpha*depths[face[0]]+beta*depths[face[1]]+gamma*depths[face[2]]
            previous=depth[y0:y1,x0:x1]
            used=(alpha>=0)&(beta>=0)&(gamma>=0)&(z>previous)
            if np.any(used):
                shade=(alpha*light[face[0]]+beta*light[face[1]]+gamma*light[face[2]])[used]
                previous[used]=z[used]
                pixel[y0:y1,x0:x1][used]=np.clip(rgba(shade[:,None]*color),0,255)
    Image.fromarray(pixel).resize((32,32), Image.Resampling.LANCZOS).save(target)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source",type=Path)
    parser.add_argument("model",type=Path)
    parser.add_argument("portrait",type=Path)
    args=parser.parse_args()
    rig=Rig(args.source)
    write_model(rig,args.model)
    portrait(rig,args.portrait)
    print(f"Baked {sum(len(p[1]) for p in rig.parts)} triangles and {len(CLIPS)} clips from {args.source.name}")


if __name__ == "__main__":
    main()
