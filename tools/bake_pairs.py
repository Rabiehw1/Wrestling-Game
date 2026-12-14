"""Reproduce the old 16-joint motion guides in assets/reference only.

This historical importer is only for rebuilding the offline archive. Pass
the parent directory of v9, v13 and v17. Use bake_roster.py for the game.
"""
import sys
from pathlib import Path
import numpy as np
from import_relampago import Model
from import_relampago_rig import JOINTS, TO_GAME, TO_SOURCE, trs, quantize, sample

dest = Path(__file__).resolve().parents[1]/'assets'/'reference'
src = Path(sys.argv[1])
models = {}


def clip(folder, file, name):
    path = src/folder/'out'/file
    if path not in models:
        models[path] = Model(path)
    m = models[path]
    d = m.doc
    skin = d['skins'][0]
    joints = skin['joints'][:16]
    nodes = d['nodes']
    assert tuple(nodes[i]['name'] for i in joints)==JOINTS
    inverse = m.accessor(skin['inverseBindMatrices'],'MAT4').reshape(-1,4,4).transpose(0,2,1)[:16]
    anim = next(a for a in d['animations'] if a['name']==name)
    tracks = {}
    for c in anim['channels']:
        sam = anim['samplers'][c['sampler']]
        field = c['target']['path']
        tracks[c['target']['node'], field] = m.accessor(sam["input"],"SCALAR").ravel(), m.accessor(sam["output"],'VEC4' if field=='rotation' else 'VEC3')
    parent = {c:i for i,n in enumerate(nodes) for c in n.get('children',[])}
    length = max(len(t) for t,v in tracks.values())
    world = {}
    for i in joints:
        def prop(key, default):
            arr = tracks.get((i,key))
            if arr is None:
                return np.broadcast_to(nodes[i].get(key,default),(length,len(default)))
            times,keys=arr
            if len(keys)==length: return keys
            return [sample(times,keys,t, key=="rotation",False) for t in np.linspace(0,times[-1],length)]
        local = np.array([trs(t,r,s) for t,r,s in zip(prop('translation',[0]*3),
                       prop('rotation',[0,0,0,1]),prop('scale',[1]*3))])
        world[i] = world.get(parent[i],np.eye(4)) @ local
    return TO_GAME @ np.stack(list(world.values()),axis=1) @ inverse @ TO_SOURCE


def roles(key):
    if key in ('BackRise','ProneRise'):
        return [clip('v9','Blaze-Ring.glb',key)]*2
    if key in ('HighArc','ThunderFall'):
        a,b = ('Blaze','Thunder') if key=='HighArc' else ('Thunder','Blaze')
        cut = slice(612,712) if key=='HighArc' else slice(168,251)
        return [clip('v17',f'{n}-V17.glb','Exchange')[cut] for n in (a,b)]
    if key in ('BackDrop','HipToss'):
        return [clip('v13',f'{n}-V13.glb',key+'_'+role)
                for n,role in [('Blaze','Lead'),('Thunder','Receive')]]
    return [clip('v9','Blaze-Ring.glb',key+'_'+role) for role in 'AB']


keys = '''QuickTie PowerTie TiePressure CountHold BodyBlow ShortForearm CollarSnap TieKnee
ArmDrag HipToss VerticalSuplex HighArc ThunderFall BackDrop BridgeThrow RearPull FacePlant
Cradle SeatSnap SnapToss DrivingSlam ScoopDrop KneeFold Sweep Trip BackRise ProneRise Cover'''.split()
blob = bytearray()
lines = []
for key in keys:
    a,b = roles(key)
    assert a.shape==b.shape
    pair = np.stack((a,b),axis=1)
    # Use one shared stage. Preserve the entire throw and receiver travel.
    if key in ('HighArc','ThunderFall'):
        pair[:,:,:,[0,2],:] *= -1
    origin = pair[0,:,0,[0,2],3].mean(axis=1)
    if key in ('CountHold','Cover'):
        origin[:] = 0
    pair[:,:,:,0,3] -= origin[0]
    pair[:,:,:,2,3] -= origin[1]
    if key in ("HighArc","VerticalSuplex","BackDrop"):
        # Continue from the bridge into a planted recovery, preserving the fall.
        impact = {"HighArc":70,"VerticalSuplex":45,"BackDrop":37}[key]
        first = impact + 10
        rise = clip("v9","Blaze-Ring.glb","BackRise").copy()
        pelvis = pair[first,0,1] @ [0,.868,0,1]
        rise[:,:,0,3] += pelvis[0]
        rise[:,:,2,3] += pelvis[2]
        pair = np.concatenate([pair[:first],pair[np.minimum(np.arange(first,first+len(rise)),len(pair)-1)]])
        for j,pose in enumerate(rise):
            weight = min(1,j/7)
            pair[first+j,0] = pair[first+j,0]*(1-weight) + pose*weight
    # Grounded bodies use the pelvis as their anchor. The match simulation
    # resumes at the recorded ending positions, including side travel.
    def landmark(bone, y):
        return pair[:,:,bone] @ [0,y,0,1]
    pelvis = landmark(1,.868)
    head = landmark(3,1.55)
    delta = head[-1,1] - pelvis[-1,1]
    facing = np.arctan2(-delta[2],-delta[0])
    end = pelvis[-1,:,[0,2]].T.flatten()
    bounds = np.concatenate([pelvis,head],axis=1)[:,:,[0,2]]
    values = [*end,facing,*bounds.min((0,1)),*bounds.max((0,1))]
    data = ','.join(f'{v:.5f}f' for v in values)
    lines.append(f'PAIR({key},{len(blob)},{len(pair)},{data})')
    blob.extend(quantize(pair[:,:,:,:3],4096).astype('>i2').tobytes())
    print(key,len(a),np.round(pair[0,:,0,0,3],2),np.round(pair[-1,:,0,0,3],2))
(dest/'pairs.bin').write_bytes(blob)
(dest/'pairs.inc').write_text('\n'.join(lines)+'\n')
