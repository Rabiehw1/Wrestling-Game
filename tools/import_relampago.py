"""Bake the supplied unrigged Relampago GLB into the two in-ring body models."""

import argparse
from collections import defaultdict
import json
import math
from pathlib import Path
import struct

import numpy as np


PART_BONES = {
    "Torso": "BODY", "Pectoral": "BODY", "Abs": "BODY", "Trunks": "BODY",
    "Shoulder": "UPPER_ARM", "Arm": "UPPER_ARM", "Elbow": "ELBOW",
    "Forearm": "FOREARM", "Tape": "FOREARM", "Fist": "HAND", "Thumb": "HAND",
    "Thigh": "THIGH", "Knee": "KNEE", "Boot": "SHIN", "Sole": "FOOT",
}
PALETTE = {
    "skin": "SKIN", "tan": "SKIN_SHADOW", "navy": "PAD", "red": "PANEL",
    "ink": "SOLE", "gold": "TRIM", "white": "TAPE",
}
# Landmarks in the supplied Blender export, before conversion to game units.
SHOULDER = (-1.10, 5.06, 0.00)
ELBOW = (-1.51, 4.14, 0.10)
WRIST = (-1.39, 3.44, 0.72)
HIP = (-0.46, 3.22, 0.01)
KNEE = (-0.76, 1.91, 0.20)
ANKLE = (-0.89, 0.49, 0.045)
PRECISION = 4096


def game_point(glb_point):
    x, y, z = np.asarray(glb_point).T
    return np.stack((z * .303, y * .280, -x * .300), axis=-1)


def local_frame(first, last):
    along = last - first
    distance = np.linalg.norm(along)
    along /= distance
    lateral = np.array([0., 0., 1.]) - along * along[2]
    lateral /= np.linalg.norm(lateral)
    front = np.cross(lateral, along)
    return np.stack((along, front, lateral), axis=1), distance


def bone_transform(name, side):
    # The measured landmarks describe the negative-X half of the export.
    s, e, w, h, k, a = [
        game_point(np.asarray(landmark) * (-side, 1, 1))
        for landmark in (SHOULDER, ELBOW, WRIST, HIP, KNEE, ANKLE)
    ]
    if name == "BODY":
        return np.zeros(3), np.eye(3), 1
    if name == "FOOT":
        return a, np.eye(3), 1
    source, start, end, stretch = {
        "UPPER_ARM": (s, s, e, True), "ELBOW": (e, s, w, False),
        "FOREARM": (e, e, w, True), "HAND": (w, e, w, False),
        "THIGH": (h, h, k, True), "KNEE": (k, h, a, False),
        "SHIN": (k, k, a, True),
    }[name]
    axes, distance = local_frame(start, end)
    return source, axes, distance if stretch else 1


class Model:
    def __init__(self, path):
        data = path.read_bytes()
        magic, version, size = struct.unpack_from("<4sII", data)
        if magic != b"glTF" or version != 2 or size != len(data):
            raise ValueError("Expected a complete glTF 2 GLB")
        size, tag = struct.unpack_from("<I4s", data, 12)
        if tag != b"JSON":
            raise ValueError("GLB is missing its JSON chunk")
        self.doc = json.loads(data[20:20+size])
        length, tag = struct.unpack_from("<I4s", data, 20+size)
        if tag != b"BIN\0" or 28+size+length != len(data):
            raise ValueError("Expected one embedded GLB buffer")
        self.data = memoryview(data)[28+size:]

    def accessor(self, index, kind):
        a = self.doc["accessors"][index]
        v = self.doc["bufferViews"][a["bufferView"]]
        if "sparse" in a or v["buffer"] != 0:
            raise ValueError("The body import requires ordinary embedded accessors")
        shape = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[kind]
        if a["type"] != kind:
            raise ValueError("Unexpected body accessor type")
        format_code = {5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
        dtype = np.dtype(format_code[a["componentType"]])
        stride = v.get("byteStride", shape * dtype.itemsize)
        start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.ndarray((a["count"], shape), dtype=dtype, buffer=self.data, offset=start,
                          strides=(stride, dtype.itemsize))

    def parts(self):
        for node in self.doc["nodes"]:
            if "mesh" not in node:
                continue
            name = node["name"].split(".")[0]
            if name == "Mask":
                continue
            if {"matrix", "translation", "rotation", "scale", "children", "skin"} & node.keys():
                raise ValueError(f"Export {node['name']} with its transforms applied")
            pos, tris, mats = [], [], []
            for part in self.doc["meshes"][node["mesh"]]["primitives"]:
                if part.get("mode", 4) != 4 or "indices" not in part:
                    raise ValueError(f"Expected indexed triangles for {node['name']}")
                vertices = self.accessor(part["attributes"]["POSITION"], "VEC3")
                faces = self.accessor(part["indices"], "SCALAR").reshape(-1, 3)
                start = sum(map(len, pos))
                tris.extend(faces.astype(np.int32) + start)
                mats.extend([self.doc["materials"][part["material"]]["name"]] * len(faces))
                pos.append(vertices)

            points = np.vstack(pos)
            mid = points.mean(axis=0)
            if name == "Inlay":
                if mid[1] > 5:
                    continue
                bone = "SHIN" if mid[1] < 1.5 else "KNEE" if mid[1] < 2.3 else "BODY"
            else:
                bone = PART_BONES[name]
            side = 1 if mid[0] >= 0 else -1
            yield name, bone, side, game_point(points), np.array(tris), mats


def weld(points, faces):
    # Blender splits many vertices to encode the original flat normals.
    # Weld positions before reducing edges and baking new smooth normals.
    _, first, inverse = np.unique(np.round(points, 5), axis=0, return_index=True, return_inverse=True)
    return points[first].astype(np.float64), inverse[faces]


def cross_normals(points, faces):
    a, b, c = points[faces].transpose(1, 0, 2)
    return np.cross(b - a, c - a)


def reduce_edges(vertices, faces, colors, target, *, joints=None, fixed=None, attributes=None):
    while len(faces) > target:
        edges = np.vstack((faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]]))
        edges, uses = np.unique(np.sort(edges, axis=1), axis=0, return_counts=True)
        difference = vertices[edges[:, 0]] - vertices[edges[:, 1]]
        closed = np.flatnonzero(uses == 2)
        ranking = closed[np.argsort(np.sum(difference[closed]**2, axis=1), kind="stable")]
        replaced = False
        for index in ranking:
            a, b = edges[index]
            if joints is not None and joints[a] != joints[b]:
                continue
            if fixed is not None and (fixed[a] or fixed[b]):
                continue
            involved = np.any((faces == a) | (faces == b), axis=1)
            if len(set(colors[involved])) != 1:
                continue
            patch = faces[involved]
            if fixed is not None:
                # Reject an edge whose two ends share an unrelated neighbor.
                around_a = set(patch[np.any(patch == a, axis=1)].ravel())
                around_b = set(patch[np.any(patch == b, axis=1)].ravel())
                around_both = set(patch[np.any(patch == a, axis=1) & np.any(patch == b, axis=1)].ravel())
                if (around_a & around_b) != around_both:
                    continue
            updated = np.where(patch == b, a, patch)
            valid = ((updated[:, 0] != updated[:, 1]) & (updated[:, 1] != updated[:, 2]) &
                     (updated[:, 2] != updated[:, 0]))
            if not np.any(~valid) or len(faces) - np.count_nonzero(~valid) < 4:
                continue
            old = vertices[a].copy()
            old_normal = cross_normals(vertices, patch[valid])
            vertices[a] = (vertices[a] + vertices[b]) * .5
            new_normal = cross_normals(vertices, updated[valid])
            if np.any(np.sum(old_normal * new_normal, axis=1) < .30*np.sum(old_normal**2, axis=1)):
                vertices[a] = old
                continue
            kept = ~involved
            faces = np.vstack((faces[kept], updated[valid]))
            colors = np.concatenate((colors[kept], colors[involved][valid]))
            if attributes is not None:
                attributes[a] = (attributes[a] + attributes[b]) * .5
            replaced = True
            break
        if not replaced:
            break
    return faces, colors


def paint_for(name, mat):
    if name in ("Torso", "Abs", "Pectoral"):
        return "CHEST"
    if name == "Trunks" and mat == "navy":
        return "TRUNKS"
    if name in ("Boot", "Sole") and mat == "red":
        return "BOOTS"
    if name in ("Fist", "Thumb"):
        return "HAND"
    return PALETTE[mat]


def uv(point, paint, origin):
    x, y, z = point
    if paint == "CHEST":
        return math.atan2(z, x)/math.tau + .5, np.interp(y, [.80, 1.045, 1.29, 1.43, 1.58],
                                                       [1, .67, .35, .20, 0])
    if paint == "TRUNKS":
        return math.atan2(z, x)/math.tau + .5, np.clip((1.05-y)/.22, 0, 1)
    if paint == "BOOTS":
        return math.atan2(z-origin[2], x-origin[0])/math.tau + .5, np.clip((.46-y)/.46, 0, 1)
    return 0, 0


def prepare(source):
    name, bone, side, points, faces, mats = source
    points, faces = weld(points, faces)
    if name != "Inlay":
        ratio = .85 if name in ("Pectoral", "Fist", "Thumb") else .67
        faces, mats = reduce_edges(points, faces, np.asarray(mats), round(len(faces)*ratio))
    return name, bone, side, points, faces, mats


def fit_inlay(points, faces, colors, geometry):
    # Resample the inlay onto the just-simplified surface. A small raised
    # border keeps its decorative triangles clear of the ring depth buffer.
    surface = geometry[3][geometry[4]]
    a, b, c = surface.transpose(1, 0, 2)
    u, v = b-a, c-a
    determinant = u[:, 1]*v[:, 2]-u[:, 2]*v[:, 1]
    divisor = np.where(abs(determinant)>1e-9, determinant, 1)

    def front(point):
        y, z = (point[1:]-a[:, 1:]).T
        s = (y*v[:, 2]-z*v[:, 1])/divisor
        t = (z*u[:, 1]-y*u[:, 2])/divisor
        valid = (abs(determinant)>1e-9) & (s>=-1e-6) & (t>=-1e-6) & (s+t<=1+1e-6)
        x = a[:, 0]+s*u[:, 0]+t*v[:, 0]
        depth = max(point[0], np.max(x[valid])) if np.any(valid) else point[0]
        return np.array((depth+.012, point[1], point[2]))

    result, indices, colors_out = [], [], []
    for face, color in zip(points[faces], colors):
        a0, b0, c0 = face
        ab, bc, ca = (a0+b0)*.5, (b0+c0)*.5, (c0+a0)*.5
        start = len(result)
        result.extend(front(p) for p in (a0, b0, c0, ab, bc, ca))
        indices.extend(start+np.array(((0, 3, 5), (3, 1, 4), (5, 4, 2), (3, 4, 5))))
        colors_out.extend([color]*4)
    result, indices = weld(np.asarray(result), np.asarray(indices))
    return result, indices, colors_out


def add_part(chunks, source):
    name, bone, side, points, faces, mats = source
    area_normals = cross_normals(points, faces)
    normals_at = defaultdict(lambda: np.zeros(3))
    for f, mat, normal in zip(faces, mats, area_normals):
        for i in f:
            normals_at[int(i), mat] += normal
    origin, basis, unit = bone_transform(bone, side)
    for f, mat in zip(faces, mats):
        paint = paint_for(name, mat)
        bone_name = bone if bone == "BODY" else bone + ("_L" if side == 1 else "_R")
        vertices, triangles, keys = chunks[bone_name, paint]
        coords = [uv(points[i], paint, origin) for i in f]
        seam = max(s for s, _ in coords)-min(s for s, _ in coords) > .5
        indices = []
        for i, (s, t) in zip(f, coords):
            anchor = (points[i]-origin) @ basis
            anchor[0] /= unit
            normal = normals_at[int(i), mat]
            normal = normal / max(1e-9, np.linalg.norm(normal))
            encoded = (
                *np.rint(anchor*PRECISION).astype(int),
                *np.rint((normal @ basis)*127).astype(int),
                round((s+1 if seam and s<.5 else s)*255), round(t*255),
            )
            if encoded not in keys:
                keys[encoded] = len(vertices)
                vertices.append(encoded)
            indices.append(keys[encoded])
        if len(set(indices)) == 3:
            triangles.append(indices)


def bake(source, destination):
    chunks = defaultdict(lambda: ([], [], {}))
    parts = [prepare(part) for part in Model(source).parts()]
    surfaces = {}
    for part in parts:
        name, bone, side, *_ = part
        if name != "Inlay":
            add_part(chunks, part)
        if name in ("Trunks", "Knee", "Boot"):
            surfaces[bone, side if bone != "BODY" else 0] = part
    for name, bone, side, points, faces, colors in parts:
        if name != "Inlay":
            continue
        base = surfaces[bone, side if bone != "BODY" else 0]
        points, faces, colors = fit_inlay(points, faces, colors, base)
        add_part(chunks, (name, bone, side, points, faces, colors))

    lines = ["/* Generated by tools/import_relampago.py from the supplied Relampago GLB. */", ""]
    draw_list = ["static const ImportedChunk body_chunks[] = {"]
    vertex_max = 0
    face_count = 0
    for index, ((bone, paint), (vertices, triangles, _)) in enumerate(chunks.items()):
        vertex_max = max(vertex_max, len(vertices))
        face_count += len(triangles)
        if not triangles:
            raise ValueError(f"Empty {bone} {paint} chunk")
        lines += [f"static const ImportedVertex part_{index}_vertices[] = {{"]
        lines += ["    {" + ",".join(map(str, v)) + "}," for v in vertices]
        lines += ["};", f"static const ImportedFace part_{index}_faces[] = {{"]
        lines += ["    {" + ",".join(map(str, tri)) + "}," for tri in triangles]
        lines += ["};", ""]
        draw_list.append(f"    {{BONE_{bone}, PAINT_{paint}, part_{index}_vertices, part_{index}_faces, "
                         f"COUNT(part_{index}_vertices), COUNT(part_{index}_faces)}},")
    draw_list.append("};")
    lines.extend(draw_list)
    lines.append(f"enum {{ MAX_IMPORTED_VERTICES = {vertex_max} }};")
    destination.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"Baked {face_count} triangles across {len(chunks)} rigged material groups")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("source", type=Path, help="supplied unrigged Relampago GLB")
    cli.add_argument("output", type=Path, help="generated C include file")
    args = cli.parse_args()
    bake(args.source, args.output)


if __name__ == "__main__":
    main()
