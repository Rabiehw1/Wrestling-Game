"""Export standalone, editable V17 glTF files. No game or Blender required."""
import json
import struct

import numpy as np

from choreography import HIP, JOINTS, ROOT, rotation
from rig_assets import ASSETS, GAME, NAMES, PARENTS

# Convert meters with +X forward into glTF meters with +Z forward.
TO_GLTF = GAME[:3,:3]/.28
TYPES = {'<f4':5126, '<u2':5123, '|u1':5121}
FORMATS = {1:'SCALAR',2:'VEC2',3:'VEC3',4:'VEC4',16:'MAT4'}


class Document:
    def __init__(self):
        self.data = bytearray()
        self.json = dict(asset={'version':'2.0','generator':'Breakwater V17 export'},
                         nodes=[],animations=[],meshes=[],skins=[],textures=[],
                         images=[],materials=[],accessors=[],bufferViews=[])

    def push(self, key, item):
        entries = self.json[key]
        entries.append(item)
        return len(entries)-1

    def buffer(self, raw):
        i = self.push('bufferViews',dict(buffer=0,byteOffset=len(self.data),byteLength=len(raw)))
        self.data.extend(raw)
        self.data.extend(bytes(-len(self.data)%4))
        return i

    def accessor(self, values, kind='<f4', bounds=False):
        a = np.asarray(values,dtype=kind)
        view = self.buffer(a.tobytes())
        obj = dict(bufferView=view,componentType=TYPES[a.dtype.str],count=len(a),
                   type=FORMATS[a.shape[1]])
        if bounds:
            obj.update(min=a.min(0).tolist(),max=a.max(0).tolist())
        return self.push('accessors',obj)

    def save(self, path):
        for key in ('images','textures'):
            if not self.json[key]:
                del self.json[key]
        self.json['buffers'] = [dict(byteLength=len(self.data))]
        js = json.dumps(self.json,separators=(',',':'),allow_nan=False).encode()
        js += b' '*(-len(js)%4)
        header = struct.pack('<4sIII4s',b'glTF',2,28+len(js)+len(self.data),len(js),b'JSON')
        path.write_bytes(header+js+struct.pack('<I4s',len(self.data),b'BIN\0')+self.data)


def texture_bytes(path):
    # glTF base-color samplers define their own sRGB interpretation. Omit
    # embedded monitor profiles, retaining the exact compressed pixel data.
    data = path.read_bytes()
    output = bytearray(data[:8])
    pos = 8
    while pos<len(data):
        size,tag = struct.unpack_from('>I4s',data,pos)
        end = pos+size+12
        if tag!=b'iCCP':
            output.extend(data[pos:end])
        pos = end
    return output


def material(doc,part):
    color = np.array(part.color)/255
    linear = np.where(color<=.04045,color/12.92,((color+.055)/1.055)**2.4)
    pbr = dict(metallicFactor=0.,roughnessFactor=.72,baseColorFactor=[*linear.tolist(),1.])
    name = part.material.lower()
    if name!='solid':
        png = name[4:] if name.startswith('kit_') else name.replace('_','-').replace('face-','head-')
        view = doc.buffer(texture_bytes(ASSETS/(png+'.png')))
        image = doc.push('images',dict(mimeType='image/png',bufferView=view))
        pbr['baseColorTexture'] = dict(index=doc.push('textures',dict(source=image)))
    return doc.push('materials',dict(name=name,pbrMetallicRoughness=pbr))


def animation(doc,name,track,hz):
    samplers,channels = [],[]
    time = doc.accessor((np.arange(len(track))/hz)[:,None],bounds=True)
    def channel(index,path,values):
        channels.append(dict(sampler=len(samplers),target=dict(node=index,path=path)))
        samplers.append(dict(input=time,output=doc.accessor(values),interpolation='LINEAR'))

    root,hips = track[:,ROOT,:3],track[:,HIP,:3]
    parent = rotation(track[:,0])
    channel(0,'translation',root@TO_GLTF)
    channel(1,'translation',np.einsum('fij,fi->fj',parent,hips-root)@TO_GLTF)
    for i in range(JOINTS):
        q = track[:,i].copy()
        q[:,:3] = q[:,:3]@TO_GLTF
        sign = np.where((q[:-1]*q[1:]).sum(1)<0,-1,1)
        q[1:] *= np.cumprod(sign)[:,None]
        channel(i,'rotation',q)
    doc.push('animations',dict(name=name,samplers=samplers,channels=channels))


def export(rig,directory):
    doc = Document()
    name = rig.name.title()
    bind = rig.bind@TO_GLTF
    for i,parent in enumerate(PARENTS):
        xyz = bind[i]-bind[parent] if parent>=0 else bind[i]
        node = dict(name=NAMES[i],translation=xyz.tolist())
        children = [j for j,p in enumerate(PARENTS) if p==i]
        if children:
            node['children'] = children
        doc.push('nodes',node)
    inv = np.tile(np.eye(4),(JOINTS,1,1))
    inv[:,3,:3] = -bind  # glTF stores MAT4 columns consecutively
    doc.push('skins',dict(name=name+' rig',skeleton=0,joints=list(range(JOINTS)),
                         inverseBindMatrices=doc.accessor(inv.reshape(JOINTS,16))))
    materials = {}
    primitives = []
    for part in rig.parts:
        item = (part.material,part.color)
        if item not in materials:
            materials[item] = material(doc,part)
        joints = np.zeros((len(part.pos),4),dtype=np.uint8)
        weights = np.zeros((len(part.pos),4))
        for j,k in enumerate(part.bones):
            if k<JOINTS:
                joints[j,0],weights[j,0] = k,1
            else:
                a,b,t = rig.mixes[k-JOINTS]
                joints[j,:2],weights[j,:2] = [a,b],[1-t,t]
        norm = part.norm/np.linalg.norm(part.norm,axis=1,keepdims=True)
        if not np.isfinite(norm).all():
            raise ValueError(f'Invalid normal in {name}')
        attributes = dict(POSITION=doc.accessor(part.pos@TO_GLTF,bounds=True),
                          NORMAL=doc.accessor(norm@TO_GLTF),
                          JOINTS_0=doc.accessor(joints,'u1'),WEIGHTS_0=doc.accessor(weights))
        if part.material!='SOLID':
            attributes['TEXCOORD_0'] = doc.accessor(part.uv)
        index = doc.accessor(part.faces.reshape(-1,1),'<u2')
        primitives.append(dict(attributes=attributes,indices=index,material=materials[item]))
    doc.push('meshes',dict(name=name,primitives=primitives))
    mesh = doc.push('nodes',dict(name=name,mesh=0,skin=0))
    doc.json.update(scene=0,scenes=[dict(name=name,nodes=[mesh,0])])
    for key,t in rig.clips.items():
        old = rig.name=='relampago' and key in ('victory','jab','recoil','guard')
        animation(doc,key.title(),t,18 if old else 24)
    for opponent,holds in rig.clinch.items():
        for key,tracks in holds.items():
            for role,t in zip(('Lead','Receive'),tracks):
                animation(doc,f'{key}_{role}_vs_{opponent.title()}',t,24)
    for opponent,tracks in rig.strong_suplex.items():
        for role,t in zip(('Lead','Receive'),tracks):
            animation(doc,f'StrongVerticalSuplex_{role}_vs_{opponent.title()}',t,60)
    for key,tracks in rig.pairs.items():
        for role,t in zip(('Lead','Receive','GetUp','FollowThrough'),tracks):
            animation(doc,key+'_'+role,t,24 if role in ('Lead','Receive') else (len(t)-1)/.7)
    doc.save(directory/(name+'-V17.glb'))
