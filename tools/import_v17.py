"""Build textured N64 meshes from the two V17 GLBs. Pass their directory as argv[1]."""
from io import BytesIO
from pathlib import Path
import sys

import numpy as np
from PIL import Image

from import_relampago import Model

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


def textures(path, actor):
    """Refresh portraits and TMEM-sized color maps. Rigging lives in rig_assets."""
    model = Model(path)
    doc = model.doc
    parts = []
    for index,primitive in enumerate(doc['meshes'][0]['primitives']):
        mat = doc['materials'][primitive['material']]['pbrMetallicRoughness']
        if 'baseColorTexture' in mat:
            source = doc['textures'][mat['baseColorTexture']['index']]['source']
            view = doc['bufferViews'][doc['images'][source]['bufferView']]
            start = view.get('byteOffset',0)
            image = Image.open(BytesIO(model.data[start:start+view['byteLength']])).convert('RGB')
            size = (32,64) if image.height > image.width else (64,32)
            image = image.resize(size, Image.Resampling.LANCZOS)
            image.save(ASSETS / f"{actor.name}_{index}.png")
            texture = np.asarray(image)
        else:
            texture = np.array(actor.parts[index].color).reshape(1,1,3)
        part = actor.parts[index]
        parts.append((part.pos,part.norm,part.uv,part.faces,texture))
    portrait(parts,actor.name)


if __name__ == '__main__':
    from bake_roster import main
    from rig_assets import original
    for fighter in ('Blaze','Thunder'):
        file = Path(sys.argv[1]) / f"{fighter}-V17.glb"
        if file.exists():
            textures(file,original(file))
    main()
