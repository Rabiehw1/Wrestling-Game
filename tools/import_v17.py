"""Build textured N64 meshes from the two V17 GLBs. Pass their directory as argv[1]."""
from io import BytesIO
from pathlib import Path
import sys

import numpy as np
from PIL import Image

from import_relampago import Model
from import_relampago_rig import JOINTS, TO_GAME, FIXED, initializer, quantize, rgba

ASSETS = Path(__file__).resolve().parents[1] / "assets"


def portrait(parts, name):
    # Orthographic headshot from the textured bind pose.
    side = 128
    pixels = np.empty((side, side, 3), dtype=np.uint8)
    pixels[:] = (38, 21, 19) if name == "blaze" else (12, 24, 41)
    depth = np.full((side, side), -np.inf)
    y, x = np.mgrid[:side, :side] + .5
    for pos, normal, uv, faces, texture in parts:
        screen = np.column_stack((64 + 280 * (pos @ [.16, 0, .987]), 65 - 280 * (pos[:,1] - 1.65)))
        z = pos @ [.987, 0, -.16]
        light = .69 + .48 * np.maximum(0, normal @ [.78, .60, -.18])
        for face in faces:
            a, b, c = screen[face]
            if max(a[1], b[1], c[1]) < 0 or min(a[1], b[1], c[1]) >= side:
                continue
            u, v = b-a, c-a
            area = u[0]*v[1] - u[1]*v[0]
            if abs(area) < 1e-5:
                continue
            beta = ((x-a[0])*v[1] - (y-a[1])*v[0]) / area
            gamma = (u[0]*(y-a[1]) - u[1]*(x-a[0])) / area
            weights = np.stack((1-beta-gamma, beta, gamma), axis=-1)
            dist = weights @ z[face]
            mask = (weights.min(axis=2) >= 0) & (dist > depth)
            if mask.any():
                depth[mask] = dist[mask]
                s,t = np.rint((weights[mask] @ uv[face]) * (np.array(texture.shape[1::-1])-1)).astype(int).T
                pixels[mask] = np.clip(texture[t,s] * (weights[mask] @ light[face])[:,None],0,255)
    Image.fromarray(pixels).resize((32,32), Image.Resampling.LANCZOS).save(ASSETS / f"portrait-{name}.png")


def bake(path, name, materials):
    model = Model(path)
    doc = model.doc
    joints = [doc['nodes'][i]['name'] for i in doc['skins'][0]['joints']]
    if joints != list(JOINTS) + ['Fingers.R','Fingers.L']:
        raise ValueError("Unexpected V17 skeleton")
    # The match rig moves each group of fingers with its palm.
    remap = np.array(list(range(16)) + [6,9])
    lines, groups, parts = [], [], []
    for index, primitive in enumerate(doc['meshes'][0]['primitives']):
        prefix = f"{name}_{index}"
        mat = doc['materials'][primitive['material']]['pbrMetallicRoughness']
        token = "SOLID"
        color = rgba(np.array(mat.get('baseColorFactor', [1]*4)[:3]))
        if 'baseColorTexture' in mat:
            token = 'KIT_' + prefix.upper()
            source = doc['textures'][mat['baseColorTexture']['index']]['source']
            view = doc['bufferViews'][doc['images'][source]['bufferView']]
            start = view.get('byteOffset',0)
            image = Image.open(BytesIO(model.data[start:start+view['byteLength']])).convert('RGB')
            size = (32,64) if image.height > image.width else (64,32)
            image = image.resize(size, Image.Resampling.LANCZOS)
            image.save(ASSETS / f"{prefix}.png")
            materials.append(f'KIT({token}, "rom:/{prefix}.sprite")')
            texture = np.asarray(image)
        else:
            texture = color.reshape(1,1,3)
        attr = primitive['attributes']
        pos = model.accessor(attr['POSITION'],'VEC3') @ TO_GAME[:3,:3].T
        normal = model.accessor(attr['NORMAL'],'VEC3') @ (TO_GAME[:3,:3].T/.28)
        uv = model.accessor(attr['TEXCOORD_0'],'VEC2').clip(0,1)
        weights = model.accessor(attr['WEIGHTS_0'],'VEC4')
        bones = remap[model.accessor(attr['JOINTS_0'],'VEC4')[np.arange(len(pos)),weights.argmax(axis=1)]]
        faces = model.accessor(primitive['indices'],'SCALAR').reshape(-1,3)
        if len(pos)>512 or faces.max()>=len(pos):
            raise ValueError("Invalid scene batch")
        parts.append((pos,normal,uv,faces,texture))
        verts = np.column_stack((quantize(pos,FIXED),np.rint(normal*127),bones,np.rint(uv*255))).astype(int)
        lines.append(f"static const KitVertex {prefix}_v[] = {{")
        lines.extend("    "+initializer(row)+"," for row in verts)
        lines.append("};")
        lines.append(f"static const SceneFace {prefix}_f[] = {{")
        lines.extend("    "+initializer(row)+"," for row in faces)
        lines.append("};")
        groups.append(f"    {{{prefix}_v,{prefix}_f,{len(pos)},{len(faces)},{token},"+initializer([*color,255])+"},")
    portrait(parts,name)
    return lines + [f"static const KitPart {name}_parts[] = {{", *groups, "};"]


if __name__ == '__main__':
    materials, meshes = [], []
    for fighter in ('Blaze','Thunder'):
        meshes.extend(bake(Path(sys.argv[1]) / f"{fighter}-V17.glb", fighter.lower(), materials))
    (ASSETS/'v17_mesh.inc').write_text('\n'.join(meshes)+'\n')
    (ASSETS/'v17_materials.inc').write_text('\n'.join(materials)+'\n')
