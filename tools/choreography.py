"""Offline V17 animation authoring. Target 24 Hz poses, +X toward the opponent.

A pose has 18 local joint quaternions and world-space root and hip positions.
The body rotates about its own rest pivots. No character's bind pose is read
by another character's player. Joint targets are only used at export time.
"""
from dataclasses import dataclass
import re

import numpy as np
from scipy.spatial.transform import Rotation

from rig_assets import ASSETS, NAMES, PARENTS

JOINTS = len(NAMES)
PARENT = np.array(PARENTS[1:])
ROOT, HIP = JOINTS, JOINTS+1


def quaternion(r):
    return Rotation.from_matrix(r.reshape(-1,3,3)).as_quat().reshape(r.shape[:-2]+(4,))


def rotation(q):
    return Rotation.from_quat(q.reshape(-1,4)).as_matrix().reshape(q.shape[:-1]+(3,3))


def pose(rot, root, hip):
    """Global joint rotations relative to bind -> parent-relative unit quaternions."""
    out = np.zeros((*rot.shape[:-3], JOINTS+2,4))
    local = rot.copy()
    local[...,1:,:,:] = np.swapaxes(rot[...,PARENT,:,:],-1,-2) @ rot[...,1:,:,:]
    out[...,:JOINTS,:] = quaternion(local)
    out[...,ROOT,:3],out[...,HIP,:3] = root,hip
    return out


def from_skin(frames, bind, curls=None):
    rot = frames[...,:3,:3]
    if rot.shape[1] == 16:
        # Only for archival tracks which predate the two finger channels.
        rot = np.concatenate([rot,rot[:,[6,9]]],axis=1)
        for j,side in enumerate((1,-1)):
            rot[:,16+j] = rot[:,16+j] @ finger(side,curls)
    hip = frames[:,1,:3,:3] @ bind[1] + frames[:,1,:3,3]
    return pose(rot,frames[:,0,:3,3],hip)


def forward(track,bind):
    """Return the joint origins and rotations for validation and retargeting."""
    rot = rotation(track[:,:JOINTS])
    p = np.zeros((len(track),JOINTS,3))
    p[:,0],p[:,1] = track[:,ROOT,:3],track[:,HIP,:3]
    for i,j in enumerate(PARENTS[1:],1):
        rot[:,i] = rot[:,j] @ rot[:,i]
        if i > 1:
            p[:,i] = p[:,j] + rot[:,j] @ (bind[i]-bind[j])
    return p,rot


def yaw(degrees):
    return Rotation.from_euler('y',-degrees,degrees=True).as_matrix()


def finger(side,angle):
    axis = np.array([-.109*side,.113*side,-.987])
    return Rotation.from_rotvec(np.asarray(angle)[...,None]*axis,degrees=True).as_matrix()


def placed(track,angle=0,x=0,z=0):
    result = track.copy()
    r = yaw(angle)
    result[...,0,:] = quaternion(r @ rotation(track[...,0,:]))
    result[...,ROOT:,:3] = track[...,ROOT:,:3] @ r.T + [x,0,z]
    return result


def in_place(track, heading=0):
    result = placed(track,heading)
    for k in (0,2):
        result[:,HIP,k] -= result[:,ROOT,k]
        result[:,ROOT,k] = 0
    return result


def blend(a,b,t):
    t = np.asarray(t)[...,None,None]
    out = a + t*(b-a)
    u,v = a[...,:JOINTS,:],b[...,:JOINTS,:]
    q = (1-t)*u+t*np.where((u*v).sum(-1,keepdims=True)<0,-v,v)
    out[...,:JOINTS,:] = q / np.linalg.norm(q,axis=-1,keepdims=True)
    return out


def sequence(*keys):
    """Interpolate between authored key poses. Frame numbers are inclusive."""
    clips = []
    for (a,start),(b,end) in zip(keys,keys[1:]):
        phase = np.arange(b-a)/(b-a)
        clips.append(blend(start,end,phase*phase*(3-2*phase)))
    return np.concatenate([*clips,keys[-1][1][None]])


def loop(track,n=4):
    a = track.copy()
    a[-n:] = blend(a[-n:],a[0],np.linspace(.08,1,n))
    return a


@dataclass(frozen=True)
class Style:
    # Right/left guard, lateral stance, fore/aft stance, knee flexion,
    # shoulder pitch and yaw, lead hand, punch lift, stride, cycle, grip
    guard: tuple
    width: float
    lead: float
    drop: float
    lean: float
    twist: float
    fist: int
    height: float
    stride: float
    cycle: int
    curl: float


STYLES = {
    'volt': Style(((.31,1.335,.245),(.453,1.397,-.187)),.212,.159,.069,9,-12,-1,1.49,1.06,19,58),
    'atlas': Style(((.368,1.258,.327),(.413,1.362,-.298)),.272,.112,.059,6,-4,1,1.56,1.19,22,49),
    'relampago': Style(((.316,1.275,.22),(.442,1.345,-.20)),.227,.137,.09,13,-15,-1,1.48,.975,16,63),
    'blaze': Style(((.41,1.155,.251),(.388,1.332,-.234)),.22,.063,.058,10,-4,1,1.492,.84,21,65),
    'thunder': Style(((.431,1.312,.20),(.339,1.218,-.26)),.258,-.104,.045,8,11,1,1.468,1.14,23,61)
}


def unit(x):
    return x/max(np.linalg.norm(x),1.e-9)


def align(a,b):
    a,b = unit(a),unit(b)
    cross = np.cross(a,b)
    if np.dot(a,b)<-.99999:
        cross = unit(np.cross(a,[0,0,1] if abs(a[2]) < .98 else [1,0,0]))
    return Rotation.from_rotvec(unit(cross)*np.arccos(np.clip(a@b,-1,1))).as_matrix()


def chain(rot,bind,i,root,tip,guide):
    """Fixed length two-link IK for a hand- or foot-planted key."""
    a,b = bind[i+1]-bind[i],bind[i+2]-bind[i+1]
    axis = unit(tip-root)
    plane = unit(guide-axis*(guide@axis))
    length = np.clip(np.linalg.norm(tip-root),abs(np.linalg.norm(a)-np.linalg.norm(b))+.001,
                     np.linalg.norm(a)+np.linalg.norm(b)-.001)
    distance = (a@a-b@b+length**2)/(2*length)
    elbow = distance*axis + np.sqrt(max(0,a@a-distance**2))*plane
    rot[i] = align(a,elbow)
    rot[i+1] = align(b,axis*length-elbow)


def key(rig, *, hands=None, feet=None, hips=(0,0,0), turn=0, pitch=0, tilt=0,
        curl=None, nod=0, ankle=(0,0), gaze=0):
    s,bind = STYLES[rig.name],rig.bind
    h = bind[1]+hips-[0,s.drop,0]
    walk = np.broadcast_to(np.eye(3),(JOINTS,3,3)).copy()
    walk[1] = yaw(turn*.32)
    walk[2] = yaw(s.twist+turn) @ Rotation.from_euler('zx',[-s.lean-pitch,tilt],degrees=True).as_matrix()
    walk[3] = yaw(gaze) @ Rotation.from_euler('z',-nod,degrees=True).as_matrix()
    spine = h + walk[1]@(bind[2]-bind[1])
    for index,side in enumerate((1,-1)):
        upper,thigh = (4,10) if side==1 else (7,13)
        shoulder = spine + walk[2]@(bind[upper]-bind[2])
        wrist = np.array((hands or s.guard)[index])
        chain(walk,bind,upper,shoulder,wrist,np.array([-.28,-.68,side*.76]))
        walk[upper+2] = walk[upper+1]
        amount = s.curl if curl is None else curl[index]
        walk[16+index] = walk[upper+2]@finger(side,amount)
        hip = h + walk[1]@(bind[thigh]-bind[1])
        foot = feet[index] if feet else (-side*s.lead,0,s.width*side)
        target = np.array(foot)+[0,bind[thigh+2,1],0]
        chain(walk,bind,thigh,hip,target,np.array([1.,0,side*.156]))
        walk[thigh+2] = yaw(side*7) @ Rotation.from_euler('z',ankle[index],degrees=True).as_matrix()
    return pose(walk,[0,0,0],h)


def cycle(rig):
    # Heel plant, loading, passing, toe-off. A held boot moves back by the
    # distance covered by the root between plants. The two steps alternate.
    s = STYLES[rig.name]
    stride = s.stride*.25
    height = {'atlas':.057,'thunder':.066,'volt':.076,'relampago':.095,'blaze':.071}[rig.name]
    samples = []
    for i in range(s.cycle+1):
        phase = i/s.cycle
        hands,feet,ankles = [],[],[]
        sway = np.sin(2*np.pi*phase)
        for j,side in enumerate((1,-1)):
            t = (phase + j*.5)%1
            if t<.5:
                x,y,toe = stride*(1-4*t),0,0
            else:
                u = 2*t-1
                x = stride*(2*u*u*(3-2*u)-1)
                y,toe = height*np.sin(np.pi*u)**2,-12*np.sin(2*np.pi*u)*np.sin(np.pi*u)
            feet.append((x,y,s.width*side))
            ankles.append(toe)
            hands.append(tuple(np.array(s.guard[j])+[-x*.36,-.026-.13*y,-side*.013]))
        samples.append(key(rig,hands=hands,feet=feet,ankle=ankles,turn=-7*np.cos(phase*2*np.pi),
                           hips=(0,-.024+.024*sway**2,.034*sway),pitch=3,tilt=2.4*sway))
    return np.array(samples)


def standing(rig):
    s = STYLES[rig.name]
    ready = key(rig)
    guard = sequence((0,ready),(11,key(rig,hips=(.012,-.022,.029),turn=3,nod=4)),
                     (24,key(rig,hips=(-.011,.005,.012),turn=1,nod=-2)),
                     (36,key(rig,hips=(-.012,-.013,-.029),turn=-4,nod=2)),(48,ready))
    walk = cycle(rig)
    reach = key(rig,hands=((.603,1.395,.218),(.621,1.425,-.237)),hips=(.072,-.045,0),
                pitch=10,turn=-s.twist,curl=(13,16),nod=6)
    grab = sequence((0,ready),(4,reach),(5,reach),(9,ready))
    recoil = sequence((0,ready),(2,key(rig,hips=(-.085,-.028,.02),pitch=-24,turn=17,nod=-31,
                       hands=((.21,1.16,.43),(.33,1.27,-.382)),curl=(23,18))),
                       (5,key(rig,pitch=-5,nod=-9,turn=9)),(9,ready))
    idx = 0 if s.fist==1 else 1
    windup = list(s.guard)
    windup[idx] = (.191,1.21,.32*s.fist)
    cock = key(rig,hands=windup,turn=11*s.fist,hips=(-.036,-.028,.025*s.fist),curl=(86,86))
    strike = list(s.guard)
    strike[idx] = (.86,s.height,.076*s.fist)
    strike[1-idx] = (.26,1.346,-.204*s.fist)
    impact = key(rig,hands=strike,turn=-s.twist-29*s.fist,pitch=5,nod=4,hips=(.066,-.016,-.027*s.fist),
                 tilt=6*s.fist,curl=(93,87))
    jab = sequence((0,ready),(1,cock),(4,impact),(5,blend(impact,ready,.19)),(10,ready))
    if rig.exchange is not None:
        native = from_skin(rig.exchange,rig.bind)
        rig.clips['exchange'] = native
        # The supplied V17 take includes approach, tie-up, throws and recovery.
        # Only remove horizontal root travel from player-controlled steps.
        guard = loop(in_place(native[410:443],-np.degrees(np.arctan2(
            rig.exchange[410,0,2,0],rig.exchange[410,0,0,0]))),5)
        walk = loop(in_place(native[2:24],-np.degrees(np.arctan2(
            rig.exchange[2,0,2,0],rig.exchange[2,0,0,0]))),3)
        reach = in_place(native[41:51],-np.degrees(np.arctan2(
            rig.exchange[48,0,2,0],rig.exchange[48,0,0,0])))
        grab = np.concatenate([reach,reach[-2::-1]])
    if rig.name=='relampago':
        def archive(clip,close):
            src = rig.clips[clip]
            return from_skin(src,rig.bind,close)
        guard = archive('guard',46)
        jab = archive('jab',np.interp(np.arange(16),[0,6,10,15],[46,90,90,46]))
        recoil = archive('recoil',29)
        grab = archive('clinch',np.interp(np.arange(35),[0,9,17,34],[46,15,48,46]))
        rig.clips['victory'] = archive('victory',74)
        del rig.clips['clinch']
    else:
        power = rig.name in ('atlas','thunder')
        up = key(rig,hands=((.135,2.05,.432),(.28,1.19,-.354) if power else (.156,1.987,-.432)),
                 pitch=-12,nod=-12,turn=-8,curl=(83,65))
        rig.clips['victory'] = sequence((0,ready),(14,up),(22,blend(up,ready,.13)),(34,up))
    duck = key(rig,hips=(0,-.175,0),pitch=32,nod=24,hands=((.52,1.22,.434),(.38,1.24,-.497)),
               feet=((.403,.264,.225),(-.156,0,-.225)),curl=(25,17))
    rig.clips.update(guard=guard,walk=walk,jab=jab,grab=grab,recoil=recoil,
                     enter=sequence((0,walk[0]),(12,duck),(21,key(rig,pitch=23)),(36,walk[0])))



# Each actor gets independent lead, receiver and recovery tracks. These names
# are also the identifiers used in the command sheets.
HOLDS = ('TiePressure','RearTie')
SEATED = ('SeatSnap','SnapToss','KneeFold')
UPRIGHT = ('BodyBlow','ShortForearm','CollarSnap','TieKnee','ArmWrench',
           'CircuitBreaker','LightningJab','CornerBackHit')
SIGNATURES = {'HighArc':(612,712,0), 'ThunderFall':(168,251,1)}
CUSTOM = {'ArmWrench':(14,7),'CircuitBreaker':(20,10),'LightningJab':(19,9),'CornerBackHit':(22,11)}
OMIT = ('QuickTie','PowerTie','CountHold','Cover','BackRise','ProneRise','TiePressure')


def guide_tracks():
    # The saved pairs are offline choreography guides for the missing takes.
    # Read the full frame layouts, never a joint array from another actor.
    archive = ASSETS/'reference'
    samples = np.fromfile(archive/'pairs.bin',dtype='>i2').reshape(-1,2,16,3,4)/4096
    manifest = re.findall(r'PAIR\((\w+),(\d+),(\d+)',(archive/'pairs.inc').read_text())
    return {name:samples[int(off)//768:int(off)//768+int(count)] for name,off,count in manifest}


def retarget(src, rig, basis):
    """Keep stage paths and adjust loaded leg lengths and the contact reach.

    A bridge or throw in flight keeps its arc. A planted foot constrains
    pelvis height. Retain the original hinge twist when aiming a limb.
    """
    result = src.copy()
    src_pos,src_rot = forward(src,basis)
    _,rot = forward(result,rig.bind)
    # Feet stay on the floor on long-legged frames without lengthening a shin.
    standing_height = (rig.bind[1,1]-basis[1,1])
    support = np.clip((src_pos[:,1,1]-.23)/.43,0,1)
    result[:,HIP,1] += standing_height * support
    dst,_ = forward(result,rig.bind)
    for arm in (4,7):
        origin = dst[:,arm]
        before = dst[:,arm+2]-origin
        goal = src_pos[:,arm+2]-origin
        # Swing the arm as a unit without straightening the recorded elbow.
        cross = np.cross(before,goal)
        length = np.linalg.norm(cross,axis=-1)
        angle = np.arctan2(length,(before*goal).sum(1))
        swing = Rotation.from_rotvec(cross*(angle/np.maximum(length,1.e-8))[:,None]).as_matrix()
        rot[:,arm:arm+3] = swing[:,None] @ rot[:,arm:arm+3]
        f = 16 if arm==4 else 17
        rot[:,f] = swing @ rot[:,f]
    result = pose(rot,result[:,ROOT,:3],result[:,HIP,:3])
    # Get the projected boot sole on the mat using each new rig's pivots.
    dst,_ = forward(result,rig.bind)
    y = np.minimum(dst[:,12,1],dst[:,15,1])-rig.bind[12,1]
    low = np.minimum(src_pos[:,12,1],src_pos[:,15,1])-basis[12,1]
    result[:,HIP,1] -= (y-low)*np.clip(1-abs(low)/.15,0,1)
    return result


def body_language(rig,track,amount=1):
    # Restrict variation to the neck and hands during synchronized actions.
    # The load-bearing contacts remain on the paired take's timeline.
    track = track.copy()
    tilt = {'blaze':-2,'thunder':4,'volt':-5,'atlas':7,'relampago':-9}[rig.name]
    nod = Rotation.from_euler('z',(amount*tilt*np.sin(np.linspace(0,np.pi,len(track))))[:,None],degrees=True)
    track[:,3] = (Rotation.from_quat(track[:,3])*nod).as_quat()
    return track


def standard_pair(rig,name,role,saved,basis):
    frames = saved[name][:,role]
    if name=='Cradle':
        frames = frames[:25]  # stop before the pin
    if name in SIGNATURES:
        start,stop,blaze_role = SIGNATURES[name]
        native = rig.clips.get('exchange')
        if native is not None and role == (blaze_role if rig.name=='blaze' else 1-blaze_role):
            # Put both V17 actors on the same stage. Do not overwrite the
            # original bridge or substitute another character's get-up.
            source = placed(native[start:stop],180)
            origin = frames[0,0,:,3]-source[0,ROOT,:3]
            return placed(source,0,origin[0],origin[2])
        if name=='HighArc':
            # The old export spliced a rise over the bridge at frame 80.
            # Preserve only the intact opposite role for reconstruction.
            frames = frames[:100]
            if role==0:
                frames = frames[:80]
    curl = np.interp(np.linspace(0,1,len(frames)), [0,.32,.69,.9,1],
                     [43,STYLES[rig.name].curl,55,9,16])
    sample = from_skin(frames,basis,curl)
    if name=='HighArc' and role==0:
        sample = np.concatenate([sample,np.repeat(sample[-1:],20,axis=0)])
    return body_language(rig,retarget(sample,rig,basis))


def hold(rig,role,rear):
    # The front tie in the Exchange has a wider base than a rear waist lock.
    if not rear and rig.exchange is not None and role==(0 if rig.name=='blaze' else 1):
        native = rig.clips['exchange'][52:89]
        # Keep the original actor's lateral pressure. Center the hold once.
        heading = 180 if rig.exchange[52,0,0,0]*(-1 if role else 1) < 0 else 0
        return loop(placed(native,heading),5)
    if rear:
        points = ((.565,1.08,.175),(.556,1.085,-.161)) if not role else ((.249,1.12,.23),(.18,1.18,-.23))
    else:
        points = ((.634,1.337,.259),(.654,1.405,-.137)) if not role else ((.613,1.419,.157),(.641,1.308,-.256))
    s = STYLES[rig.name]
    lean = 7 if not rear else 4
    def pressure(delta,y,turn,grip):
        return key(rig,hands=points,pitch=lean+delta*80,turn=turn-s.twist,hips=(delta,y,0),
                   curl=(grip,grip+3),tilt=turn*.4,nod=lean+6)
    light = pressure(.025,-.033,-3,48)
    strong = pressure(.053,-.073,7,s.curl)
    check = pressure(-.01,-.048,-6,51)
    track = sequence((0,light),(9,check if role else strong),(18,light),
                     (27,strong if role else check),(36,light))
    return placed(track,0 if rear or not role else 180, (1 if role else -1)*(.27 if rear else .433))


def new_contact(rig,name,role,tracks):
    count,hit = CUSTOM[name]
    rear = name=='CornerBackHit'
    start = tracks['RearTie' if rear else 'TiePressure'][role][0]
    sign = 1 if role else -1
    angle = 180 if role and not rear else 0
    pos = sign*(.27 if rear else .345)
    s = STYLES[rig.name]
    if role:
        if name=='ArmWrench':
            contact = key(rig,turn=44,pitch=31,hips=(0,-.11,.027),nod=31,
                          hands=((.202,.982,.479),(.521,1.11,-.065)),curl=(29,11))
        else:
            contact = rig.clips['recoil'][len(rig.clips['recoil'])//3] if not rear else key(
                rig,pitch=28,nod=32,hips=(.1,-.08,0),hands=((.38,1.15,.39),(.34,1.26,-.432)))
        peak = placed(contact,angle,pos+.068)
        return sequence((0,start),(max(1,hit-2),start),(hit+2,peak),(count-1,placed(rig.clips['guard'][0],angle,pos+.1)))
    if name=='ArmWrench':
        contact = key(rig,turn=-39,pitch=14,hips=(-.05,-.085,.015),curl=(71,71),
                      hands=((.25,1.105,.17),(.303,1.148,.054)))
    elif name=='CircuitBreaker':
        contact = key(rig,turn=-48,pitch=19,tilt=15,nod=15,curl=(75,52),
                      hands=((.446,1.453,-.213),(.244,1.272,-.311)))
    elif name=='CornerBackHit':
        contact = key(rig,turn=-28,pitch=7,hands=((.395,1.312,-.09),(.46,1.32,-.306)),curl=(81,39))
    else:
        contact = rig.clips['jab'][8 if rig.name=='relampago' else 4]
    ready = placed(rig.clips['guard'][0],0,pos)
    return sequence((0,start),(hit//2,blend(start,ready,.66)),(hit,placed(contact,0,pos)),(count-1,ready))


def seated_rise(rig,start,kneeling=False):
    s = STYLES[rig.name]
    side = s.fist
    # Draw one heel under the planted knee, brace one palm, then stand.
    brace = key(rig,hips=(.044,.351-rig.bind[1,1]+s.drop,.029*side),turn=13*side,pitch=21,
                hands=((.24,.298,.305),(.47,.772,-.221)),feet=((.355,0,.194),(.58,0,-.166)),
                ankle=(9,16),curl=(8,18),nod=18)
    kneel = key(rig,hips=(0,.527-rig.bind[1,1]+s.drop,0),turn=-9*side,pitch=29,
                hands=((.41,.553,.23),(.345,.788,-.258)),feet=((- .282,.088,.191),(.24,0,-.21)),
                ankle=(-46,0),curl=(20,34),nod=25)
    push = key(rig,hips=(.025,-.126,0),pitch=18,nod=12,turn=9*side,curl=(36,29))
    if kneeling:
        return sequence((0,start),(6,kneel),(12,push),(18,rig.clips['guard'][0]))
    return sequence((0,start),(5,brace),(10,kneel),(14,push),(18,rig.clips['guard'][0]))


def recovery(rig,name,track,angle,saved,basis):
    # Express the last received pose around its seated/grounded hip. Recovery
    # frame zero must reproduce it exactly, including both hands and the feet.
    x,_,z = track[-1,HIP,:3]
    start = placed(placed(track[-1],0,-x,-z),-angle)
    if name in SEATED:
        return seated_rise(rig,start,name=='KneeFold')
    prone = name=='FacePlant'
    if rig.name=='blaze' and not prone:
        rise = rig.clips['exchange'][250:306]
        rise = placed(rise,0,-rise[0,HIP,0],-rise[0,HIP,2])
        # Preserve the roll and the planted hand. Return root ownership to
        # the controller over the last part of the recorded recovery.
        rise[:,ROOT:,0] -= np.linspace(0,rise[-1,HIP,0],len(rise))[:,None]
        rise[:,ROOT:,2] -= np.linspace(0,rise[-1,HIP,2],len(rise))[:,None]
    else:
        source = saved['ProneRise' if prone else 'BackRise'][:,0]
        rise = retarget(from_skin(source,basis,np.linspace(7,STYLES[rig.name].curl,len(source))),rig,basis)
    n = len(rise)//4
    rise[:n] = blend(start,rise[:n],np.linspace(0,1,n))
    rise[-n:] = blend(rise[-n:],rig.clips['guard'][0],np.linspace(0,1,n))
    return rise


def follow_through(rig,name,track,heading):
    # Bring the lead back to his stance from the *actual* finish. The clip
    # is interruptible by walking, including when the finish was seated.
    x,_,z = track[-1,HIP,:3]
    start = placed(placed(track[-1],0,-x,-z),-heading)
    guard = rig.clips['guard'][0]
    if name in ('RearPull','BridgeThrow','HighArc'):
        # Preserve the direction of the legs until the near foot is under
        # the wrestler. Turn toward the other player during the rising step.
        if name=='HighArc':
            launch = placed(start,heading)
            sitting = key(rig,hips=(0,-.50,0),pitch=27,nod=18,
                          hands=((.19,.202,.305),(.42,.644,-.25)),
                          feet=((.664,0,.155),(.49,0,-.161)),ankle=(39,28))
            getup = seated_rise(rig,sitting)
            getup = np.concatenate([sequence((0,launch),(6,sitting))[:-1],getup])
        else:
            getup = seated_rise(rig,placed(start,heading))
        for i in range(len(getup)):
            turn = np.clip((i/(len(getup)-1)-.45)/.55,0,1)
            getup[i] = placed(getup[i],-heading*(1-turn*turn*(3-2*turn)))
        return getup
    if name in ('Cradle','FacePlant'):
        tuck = key(rig,pitch=38,nod=18,hips=(0,-.306,0),
                   hands=((.37,.235,.24),(.39,.305,-.209)),curl=(12,12))
        return sequence((0,start),(5,tuck),(10,key(rig,pitch=16)),(17,guard))
    return sequence((0,start),(12 if abs(heading)>120 else 7,guard))


def choreography(roster):
    """Bake each role against the same timeline. Metadata anchors the match."""
    guides = guide_tracks()
    # Rest positions of the archived motion guides, independent of any
    # active wrestler's proportions. Only the first 16 pivots were saved.
    basis = np.array([[0,0,0],[0,.868,0],[0,1.0108,0],[0,1.5484,0],
                      [0,1.4168,.287],[.0168,1.1368,.4172],[.224,.9212,.3696],
                      [0,1.4168,-.287],[.0168,1.1368,-.4172],[.224,.9212,-.3696],
                      [0,.868,.1246],[.0574,.5068,.2184],[0,.0896,.266],
                      [0,.868,-.1246],[.0574,.5068,-.2184],[0,.0896,-.266],
                      [.292,.86,.355],[.292,.86,-.355]])
    for rig in roster.values():
        standing(rig)
        rig.pairs = {}
        for k in HOLDS:
            rig.pairs[k] = [hold(rig,r,k=='RearTie') for r in range(2)]
        for k in guides:
            if k not in OMIT:
                rig.pairs[k] = [standard_pair(rig,k,r,guides,basis) for r in range(2)]
        for k in CUSTOM:
            rig.pairs[k] = [new_contact(rig,k,r,rig.pairs) for r in range(2)]
    metadata = {}
    for name in roster['blaze'].pairs:
        lead = roster['thunder' if name=='ThunderFall' else 'blaze'].pairs[name][0]
        received = roster['thunder' if name=='HighArc' else 'blaze'].pairs[name][1]
        pos,rot = forward(received,roster['thunder' if name=='HighArc' else 'blaze'].bind)
        # Head-to-hip only works lying down. In a seated pose the character
        # faces along the pelvis forward axis even when curled over the legs.
        if name in SEATED or name in UPRIGHT or name in HOLDS:
            facing = rot[-1,1,:,0]
        else:
            facing = pos[-1,1]-pos[-1,3]
        angle = np.arctan2(facing[2],facing[0])
        bounds = []
        for rig in roster.values():
            tracks = rig.pairs[name]
            if name not in UPRIGHT+HOLDS:
                tracks.append(recovery(rig,name,tracks[1],np.degrees(angle),guides,basis))
                direction = received[-1,HIP,:3]-lead[-1,HIP,:3]
                heading = np.degrees(np.arctan2(direction[2],direction[0]))
                tracks.append(follow_through(rig,name,tracks[0],heading))
            for track in tracks[:2]:
                joints,_ = forward(track,rig.bind)
                bounds.append(joints[:,[1,3]][:,:,[0,2]].reshape(-1,2))
        points = np.vstack(bounds)
        metadata[name] = (len(lead),*lead[-1,HIP,[0,2]],*received[-1,HIP,[0,2]],angle,
                          *points.min(0),*points.max(0))
    return metadata
