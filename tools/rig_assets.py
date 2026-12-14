"""Character sources for the V17 roster. All measurements in game meters, +X forward."""
from dataclasses import dataclass, field
from pathlib import Path
import re

import numpy as np
from scipy.spatial.transform import Rotation

from import_relampago import Model

ASSETS = Path(__file__).resolve().parents[1] / 'assets'
NAMES = ('Root', 'Pelvis', 'Spine', 'Head',
         'UpperArm.R', 'Forearm.R', 'Hand.R', 'UpperArm.L', 'Forearm.L', 'Hand.L',
         'Thigh.R', 'Shin.R', 'Foot.R', 'Thigh.L', 'Shin.L', 'Foot.L', 'Fingers.R', 'Fingers.L')
PARENTS = (-1, 0, 1, 2, 2, 4, 5, 2, 7, 8, 1, 10, 11, 1, 13, 14, 6, 9)
GAME = np.array([[0,0,.28,0],[0,.28,0,0],[-.28,0,0,0],[0,0,0,1.]])


@dataclass
class Part:
    pos: np.ndarray
    norm: np.ndarray
    uv: np.ndarray
    faces: np.ndarray
    bones: np.ndarray
    material: str
    color: tuple


@dataclass
class Wrestler:
    name: str
    bind: np.ndarray
    parts: list = field(default_factory=list)
    mixes: list = field(default_factory=list)
    # Skinning transforms indexed by frame and joint, before any stage placement.
    exchange: np.ndarray = None
    clips: dict = field(default_factory=dict)
    clinch: dict = field(default_factory=dict)
    pairs: dict = field(default_factory=dict)
    strong_suplex: dict = field(default_factory=dict)

    def influence(self, joints, weights):
        # One extra palette entry per distinct linear blend. Nothing is pruned.
        active = sorted((int(j), float(w)) for j, w in zip(joints, weights) if w > 0)
        if not active or len(active) > 2 or abs(sum(w for _, w in active) - 1) > .00001:
            raise ValueError(f'{self.name} has unsupported weights {active}')
        if len(active) == 1:
            return active[0][0]
        (a, _), (b, t) = active
        key = (a, b, t)
        if key not in self.mixes:
            self.mixes.append(key)
        return len(NAMES) + self.mixes.index(key)


def matrices(rot, pos):
    mat = np.broadcast_to(np.eye(4), rot.shape[:-2] + (4,4)).copy()
    mat[..., :3, :3] = rot
    mat[..., :3, 3] = pos
    return mat


def original(path):
    """Evaluate the GLB hierarchy in parent order, including both finger channels."""
    src = Model(path)
    doc = src.doc
    nodes = doc['nodes']
    skin, = doc['skins']
    joints = skin['joints']
    parent = {j: i for i,n in enumerate(nodes) for j in n.get('children', [])}
    if tuple(nodes[j]['name'] for j in joints) != NAMES:
        raise ValueError('Unexpected V17 joints')
    if any(parent[joints[i]] != joints[p] for i,p in enumerate(PARENTS) if p >= 0):
        raise ValueError('Unexpected V17 parent')
    inverse = src.accessor(skin['inverseBindMatrices'], 'MAT4').reshape(-1,4,4).transpose(0,2,1)
    rig = Wrestler(path.stem.split('-')[0].lower(), (GAME @ np.linalg.inv(inverse))[:, :3, 3])
    anim, = [a for a in doc['animations'] if a['name'] == 'Exchange']
    tracks = {}
    for ch in anim['channels']:
        sam = anim['samplers'][ch['sampler']]
        key = ch['target']['path']
        time = src.accessor(sam['input'], 'SCALAR').ravel()
        if sam.get('interpolation','LINEAR') != 'LINEAR' or not np.allclose(time, np.arange(len(time))/24):
            raise ValueError('Expected V17 24 Hz keys')
        tracks[ch['target']['node'],key] = src.accessor(sam['output'], 'VEC4' if key=='rotation' else 'VEC3')
    count = len(time)
    world = {}
    def pose(node):
        if node not in world:
            def attr(key, default):
                return tracks.get((node, key), np.broadcast_to(nodes[node].get(key, default), (count, len(default))))
            rot = Rotation.from_quat(attr('rotation', [0,0,0,1])).as_matrix()
            mat = matrices(rot * attr('scale', [1,1,1])[:,None], attr('translation', [0,0,0]))
            world[node] = pose(parent[node]) @ mat if node in parent else mat
        return world[node]
    rig.exchange = GAME @ np.stack([pose(j) for j in joints], axis=1) @ inverse @ np.linalg.inv(GAME)
    if count != 720 or not all((j, 'rotation') in tracks for j in joints):
        raise ValueError('Incomplete V17 take')
    for index, p in enumerate(doc['meshes'][0]['primitives']):
        def read(field, fmt):
            return src.accessor(p['attributes'][field], fmt)
        xyz = read('POSITION', 'VEC3') @ GAME[:3,:3].T
        normals = read('NORMAL', 'VEC3') @ (GAME[:3,:3].T / .28)
        faces = src.accessor(p['indices'], 'SCALAR').reshape(-1,3)
        bones = np.array([rig.influence(j,w) for j,w in zip(read('JOINTS_0','VEC4'),read('WEIGHTS_0','VEC4'))])
        mat = doc['materials'][p['material']]['pbrMetallicRoughness']
        material = f'KIT_{rig.name.upper()}_{index}' if 'baseColorTexture' in mat else 'SOLID'
        linear = np.array(mat.get('baseColorFactor', [1]*4)[:3])
        color = np.where(linear <= .0031308, linear*12.92, 1.055*linear**(1/2.4)-.055)
        rig.parts.append(Part(xyz,normals,read('TEXCOORD_0','VEC2'),faces,bones,material,
                              tuple(np.rint(color*255).astype(int))))
    return rig


def numbers(text):
    return np.array([list(map(int, row.split(','))) for row in re.findall(r'\{([-\d,]+)\}',text)])


def thunder_from_archive(blaze):
    # Same exported hand and elbow vertices in both V17 meshes, even where
    # Thunder's wrist tape and gloves split the triangles across materials.
    text = (ASSETS/'reference/v17_mesh.inc').read_text()
    rig = Wrestler('thunder', blaze.bind.copy())
    weights = {}
    for part in blaze.parts:
        for xyz, b in zip(part.pos,part.bones):
            weights[tuple(np.rint(xyz*4096).astype(int))] = int(b)
    rig.mixes = list(blaze.mixes)
    for i, v, f in re.findall(r'KitVertex thunder_(\d+)_v\[\] = \{(.*?)\};\s*static const SceneFace thunder_\1_f\[\] = \{(.*?)\};',text,re.S):
        mat, rgb = re.search(r'thunder_'+i+r'_f,\d+,\d+,(\w+),\{([\d,]+)\}',text).groups()
        a = numbers(v)
        bones = [weights.get(tuple(row[:3]), row[6]) if row[6] in (4,5,6,7,8,9) else row[6] for row in a]
        rig.parts.append(Part(a[:,:3]/4096,a[:,3:6]/127,a[:,7:]/255,numbers(f),np.array(bones),mat,
                              tuple(map(int,rgb.split(',')[:3]))))
    if len(rig.parts) != 15:
        raise ValueError('Incomplete Thunder geometry')
    return rig


def relampago():
    text = (ASSETS/'relampago_rig.inc').read_text()
    bind = numbers(text.split('relampago_bind_centers[][3] = {')[1].split('};')[0])/4096
    fingers = [[.281,.854,.354],[.281,.854,-.354]]
    rig = Wrestler('relampago', np.vstack([bind, fingers]))
    for i,v,f in re.findall(r'RigVertex skin_(\d+)\[\] = \{(.*?)\};\s*static const RigTriangle faces_\1\[\] = \{(.*?)\};',text,re.S):
        a = numbers(v)
        xyz, bones = a[:,:3]/4096, a[:,6].copy()
        color = re.search(r'COUNT\(faces_'+i+r'\), \{([\d,]+)\}',text)[1]
        for hand, finger in [(6,16),(9,17)]:
            distal = (bones==hand) & (xyz[:,0]>.275) & (xyz[:,1]<.883)
            bones[distal] = finger
        rig.parts.append(Part(xyz,a[:,3:6]/127,np.zeros((len(a),2)),numbers(f),bones,'SOLID',
                              tuple(map(int,color.split(',')[:3]))))
    for key, data in re.findall(r'clip_(\w+)\[\]\[RIG_BONES\]\[12\] = \{(.*?)\};',text,re.S):
        samples = numbers(data).reshape(-1,16,3,4)/4096
        rig.clips[key] = matrices(samples[...,:3],samples[...,3])
    return rig


def original_design(name):
    """Sculpt the two Breakwater wrestlers in their own rest poses.

    The profiles are in meters. Their shoulder, waist, wrist and ankle lines
    are part of each design, with painted UVs wrapping from the back seam.
    """
    heavy = name == 'atlas'
    skin = (169,110,83) if heavy else (205,141,103)
    tape = (50,42,39) if heavy else (231,235,219)
    trim = (226,93,35) if heavy else (58,197,202)
    leather = (40,34,41) if heavy else (24,44,54)
    white = (255,255,255)
    if heavy:
        spine = [[0,0,0],[0,.921,0],[0,1.074,0],[.013,1.636,0]]
        arm = [[0,1.500,.345],[.038,1.173,.487],[.237,.935,.435]]
        leg = [[0,.921,.150],[.057,.536,.238],[0,.098,.278]]
        finger = [.303,.864,.42]
        chest = [(.927,.181,.234),(1.044,.189,.255),(1.168,.184,.251),(1.313,.20,.303),
                 (1.429,.228,.365),(1.519,.207,.378),(1.585,.156,.324),(1.63,.122,.152),(1.72,.10,.11)]
        jaw = [(1.619,.092,.084),(1.653,.123,.119),(1.697,.132,.139),(1.746,.130,.148),
               (1.781,.138,.152),(1.829,.139,.153),(1.894,.135,.145),(1.943,.106,.115),(1.96,.025,.025)]
        girth, band = 1.12, .247
    else:
        spine = [[0,0,0],[0,.884,0],[0,1.020,0],[.017,1.547,0]]
        arm = [[0,1.402,.298],[.021,1.113,.423],[.232,.902,.373]]
        leg = [[0,.884,.121],[.061,.513,.203],[0,.088,.247]]
        finger = [.301,.838,.358]
        chest = [(.884,.143,.194),(.991,.148,.203),(1.118,.142,.212),(1.224,.157,.25),
                 (1.331,.189,.311),(1.416,.179,.332),(1.484,.127,.285),(1.532,.098,.124),(1.615,.085,.093)]
        jaw = [(1.521,.077,.066),(1.561,.106,.097),(1.607,.113,.116),(1.653,.118,.13),
               (1.692,.13,.138),(1.746,.126,.137),(1.782,.122,.136),(1.824,.084,.099),(1.85,.013,.017)]
        girth, band = 1., .211
    def mirror(rows):
        return [[x,y,-z] for x,y,z in rows]
    rig = Wrestler(name,np.array(spine+arm+mirror(arm)+leg+mirror(leg)+[finger]+mirror([finger]),float))
    def surface(rings, n, color, mat='SOLID', transform=None):
        # Each row is (joint, center, front depth, side radius, V, nose relief).
        points, weights, tex, tris = [], [], [], []
        for row,(joint,center,rx,rz,v,relief) in enumerate(rings):
            for j in range(n+1):
                theta = (j/n-.5)*2*np.pi
                c,s = np.cos(theta), np.sin(theta)
                delta = np.array([rx*c + relief*max(0,c)**10,0,rz*s])
                xyz = np.array(center)+delta
                points.append(transform(xyz) if transform else xyz)
                weights.append(joint)
                tex.append([j/n,v])
                if row and j:
                    b = len(points)-1
                    a = b-n-1
                    tris.extend([(a-1,b-1,b),(a-1,b,a)])
        xyz = np.array(points)
        faces = np.array(tris)
        a,b,c = xyz[faces].transpose(1,0,2)
        normal = np.zeros_like(xyz)
        for idx in faces.T:
            np.add.at(normal,idx,np.cross(b-a,c-a))
        for k in range(0,len(points),n+1):
            normal[k] = normal[k+n] = normal[k]+normal[k+n]
        normal /= np.maximum(1e-12,np.linalg.norm(normal,axis=1)[:,None])
        rig.parts.append(Part(xyz,normal,np.array(tex),faces,np.array(weights),mat,color))

    def wrap(bone, rows, n, color, mat='SOLID', transform=None):
        surface([(bone, (x,y,z), depth,width,1-i/(len(rows)-1),0)
                 for i,(x,y,z,depth,width) in enumerate(rows)],n,color,mat,transform)
    def fabric(item):
        return item+'_'+name.upper()

    # Sternum, clavicles, neck, and a separate jaw and brow contour.
    waist = rig.influence([1,2],[.45,.55])
    surface([(1 if i==0 else waist if i==1 else 2, (0,y,0), d,w,1-i/8,.015 if i==4 else 0)
             for i,(y,d,w) in enumerate(chest)],14,white,fabric('GEAR'))
    surface([(3,(.018 if i<5 else 0,y,0),d,w,1-i/8,[0,.006,.009,.033,.01,.004,0,0,0][i])
             for i,(y,d,w) in enumerate(jaw)],16,white,fabric('FACE'))
    top = jaw[-1][0]
    wrap(3,[(0,top-.01,0,.065,.065),(0,top+.001,0,.001,.001)],10,(44,32,29))
    waist_y = spine[1][1]
    wrap(1,[(0,waist_y+y,0,r*girth,band*w) for y,r,w in
            [(-.119,.07,.48),(-.069,.156,1),(.044,.174,1.06),(.124,.171,1.01)]],
         12,white,fabric('TRUNKS'))
    wrap(1,[(0,waist_y+.104,0,.174*girth,band*1.025),(0,waist_y+.129,0,.173*girth,band*1.026)],12,trim)
    for sign,upper,thigh,knuckle in [(1,4,10,16),(-1,7,13,17)]:
        fore,hand = upper+1,upper+2
        shin,foot = thigh+1,thigh+2
        shoulder,elbow,wrist = rig.bind[upper:hand+1]
        hip,knee,ankle = rig.bind[thigh:foot+1]
        def between(a,b,t):
            return (1-t)*a+t*b
        def sleeve(j,a,b,shape,color,n=8,mat='SOLID'):
            wrap(j,[(*between(a,b,t),r*girth,w*girth) for t,r,w in shape],n,color,mat)

        # Deltoid cap, biceps and forearm overlap around the elbow hinge.
        sleeve(upper,shoulder,elbow,[(1.14,.035,.037),(.94,.077,.081),(.55,.111,.094),
              (.25,.109,.112),(-.012,.122,.122),(-.24,.09,.092),(-.34,.015,.012)],skin)
        sleeve(upper,shoulder,elbow,[(.57,.114,.098),(.5,.116,.102)],trim)
        sleeve(fore,elbow,wrist,[(1.06,.047,.054),(.78,.068,.073),(.38,.092,.081),
              (.13,.086,.082),(-.12,.046,.046)],skin)
        sleeve(fore,elbow,wrist,[(.96,.061,.067),(.85,.07,.075),(.57,.09,.084)],tape)
        sleeve(fore,elbow,wrist,[(.67,.088,.085),(.6,.092,.086)],trim)
        if heavy:
            sleeve(fore,elbow,wrist,[(.36,.102,.094),(.11,.112,.10),(-.22,.105,.092)],leather)

        # A separate palm, thumb and articulated row of knuckles.
        axis = wrist-rig.bind[knuckle]
        axis /= np.linalg.norm(axis)
        across = np.cross([0,0,1],axis)
        across /= np.linalg.norm(across)
        basis = np.column_stack((across,axis,np.cross(across,axis)))
        def palm(x):
            return wrist+basis@x
        wrap(hand,[(0,-.11,0,.034,.043),(0,-.077,0,.048,.065),(0,-.029,0,.051,.058),
                   (0,.017,0,.044,.047)],6,skin,transform=palm)
        wrap(hand,[(.036,-.091,-.035*sign,.014,.019),(.048,-.05,-.04*sign,.025,.019),
                   (.037,-.02,-.034*sign,.01,.01)],5,skin,transform=palm)
        wrap(knuckle,[(.01,-.168,0,.006,.025),(.004,-.147,0,.027,.05),
                       (0,-.112,0,.037,.059),(0,-.078,0,.036,.052)],7,skin,transform=palm)

        sleeve(thigh,hip,knee,[(1.055,.072,.069),(.88,.094,.093),(.51,.127,.111),
              (.24,.135,.121),(-.028,.105,.088)],skin,10)
        sleeve(thigh,hip,knee,[(.27,.14,.127),(.14,.133,.121),(-.012,.116,.10)],leather if heavy else (24,100,113))
        sleeve(shin,knee,ankle,[(1.04,.066,.067),(.76,.076,.077),(.46,.096,.093),
              (.26,.10,.096),(.068,.085,.083)],white,8,fabric('BOOTS'))
        sleeve(shin,knee,ankle,[(.239,.104,.10),(.06,.121,.108),(-.135,.109,.099),(-.18,.079,.08)],leather)
        sleeve(shin,knee,ankle,[(.102,.12,.109),(.054,.124,.112)],trim)
        z = ankle[2]
        wrap(foot,[(.062,.018,z,.165*girth,.093*girth),(.072,.058,z,.167*girth,.102*girth),
                   (.043,.104,z,.139*girth,.095*girth),(0,.147,z,.078*girth,.071*girth)],10,leather)
        wrap(foot,[(.064,0,z,.005,.005),(.064,.002,z,.168*girth,.097*girth),
                   (.064,.029,z,.171*girth,.101*girth)],10,trim)
    return rig
