"""Strong front body lock to vertical suplex, authored at 60 ticks per second.

The two roles are fitted together in stage space. Their hand and foot solves
are baked into ordinary local rotations, including the two finger channels.
"""
import numpy as np
from scipy.interpolate import PchipInterpolator
from scipy.spatial.transform import Rotation, Slerp

from choreography import blend, forward, quaternion, rotation
from clinch import Body, mix, smooth, vector as v
from movesets import REFINED


TRANSFER = 14
CONTACT, COUNT = REFINED['VerticalSuplex']
IMPACT = (CONTACT*60+12)//24
DURATION = (COUNT*60+12)//24
T = np.arange(DURATION+TRANSFER+1)


def ramp(start,end):
    return smooth((T-start)/(end-start))


def curve(*points,clock=T):
    ticks,values = zip(*points)
    return PchipInterpolator(ticks,values)(np.clip(clock,ticks[0],ticks[-1]))


def axis(name,degrees):
    angles = np.broadcast_to(degrees,T.shape)
    return Rotation.from_euler(name,angles[:,None],degrees=True).as_matrix()


def qblend(a,b,weight):
    qa,qb = quaternion(a),quaternion(b)
    u = weight.reshape((len(weight),)+(1,)*(qa.ndim-1))
    return rotation((1-u)*qa+u*np.where(np.sum(qa*qb,axis=-1,keepdims=True)<0,-qb,qb))


def follow(src,dst,weight):
    """Unwrap the whole arm path so a hand cannot reverse mid-release."""
    def unwrap(q):
        dot = np.sum(q[:-1]*q[1:],axis=-1)
        return q*np.cumprod(np.r_[1,np.where(dot<0,-1,1)])[:,None]
    start = np.searchsorted(weight,0,side='right')
    stop = np.searchsorted(weight,1)
    mid = (start+stop)//2
    a,b = unwrap(quaternion(src)),unwrap(quaternion(dst))
    return rotation(mix(a,-b if a[mid]@b[mid]<0 else b,weight))


class Take(Body):
    def __init__(self,actor,track):
        self.bind = actor.bind
        self.j,self.rot = forward(track,self.bind)

    def update(self):
        self.j,self.rot = forward(self.track(),self.bind)


def sources(actor,partner,role):
    # Use the draw-in of a settled body lock. Playback blends in from the
    # exact phase the player was in when they chose the follow-up.
    lock = actor.clinch[partner.name]['BodyLock'][role]
    hold = blend(lock[18],lock[19],np.full(T.shape,.4))
    take = actor.pairs['VerticalSuplex'][role]
    if len(take)!=COUNT:
        raise ValueError('Recheck the vertical suplex contact and release keys')
    # Preserve the original landing and the entire recovery handoff.
    frame = np.interp(np.maximum(T-TRANSFER,6),[0,IMPACT,DURATION],[0,CONTACT,COUNT-1])
    lo = np.minimum(frame.astype(int),COUNT-2)
    fall = blend(take[lo],take[lo+1],frame-lo)
    start = blend(hold,fall,ramp(0,34))
    return Take(actor,start),Take(actor,hold),Take(actor,fall)


def load(a,ah,af):
    """Step the trailing boot in, sink, then drive up from planted feet."""
    height = a.bind[1,1]-.868
    hips = curve((0,ah.j[0,1]),(12,[-.242,.715+height,.064]),(23,[-.285,.730+height,.048]),
                 (36,[-.312,.642+height,.03]),(46,[-.337,.731+height,.031]),
                 (58,[-.365,.84+height,.028]),(70,[-.368,.865+height,.022]))
    a.j[:,1] = mix(mix(ah.j[:,1],hips,ramp(0,6)),af.j[:,1],ramp(40,73))
    a.rot[:,2] = a.rot[:,2]@axis('y',curve((0,0),(11,6),(34,19),(52,17),(68,9),(86,5),(105,0)))
    a.rot[:,3] = a.rot[:,3]@axis('x',curve((0,0),(15,10),(36,12),(60,19),(88,13),(112,0)))
    a.update()
    for i,side in ((10,1),(13,-1)):
        step = ramp(14,31) if side==-1 else ramp(37,52)
        goal = mix(ah.j[:,i+2],af.j[:,i+2],step)
        goal[:,1] += (.062 if side==-1 else .03)*np.sin(np.pi*step)
        if side==1:
            goal[:,2] -= .044*np.sin(np.pi*ramp(18,49))
        a.chain(i,goal,v(1,0,side*(.42+side*.33*(1-ramp(0,45)))))
        a.rot[:,i:i+2] = qblend(a.rot[:,i:i+2],af.rot[:,i:i+2],ramp(54,74))
        a.rot[:,i+2] = qblend(ah.rot[:,i+2],af.rot[:,i+2],step)
    a.update()


def invert(a,b,bh,bf):
    """Pivot the receiver's upper chest around the lead's far shoulder."""
    fold = curve((0,10.4),(10,23),(21,47),(32,71),(38,78),(47,83),(57,118),(68,165),(75,179))
    roll = curve((0,0),(18,-11),(33,-21),(54,-23),(73,-20),(93,-16),(109,0))
    facing = np.diag([-1.,1.,-1.])
    turn = axis('z',fold)@axis('x',roll)@facing
    look = axis('z',fold+7)@axis('x',roll*.61)@facing@axis('y',-14)
    b.rot[:,2] = qblend(qblend(bh.rot[:,2],turn,ramp(0,10)),bf.rot[:,2]@axis('x',-roll),ramp(43,70))
    b.rot[:,3] = qblend(qblend(bh.rot[:,3],look,ramp(3,21)),bf.rot[:,3],ramp(46,84))
    b.rot[:,1] = qblend(bh.rot[:,1],bf.rot[:,1],ramp(7,36))
    shoulder = a.j[:,7]+v(curve((0,.13),(34,.106),(56,.09),(74,.166),(91,.135),(108,.008)),
                          curve((0,-.105),(36,-.122),(52,-.174),(74,-.181),(95,-.107),(110,-.09)),
                          -.047+.021*ramp(24,70))
    hips = shoulder-b.rot[:,2]@(b.bind[3]-b.bind[2])-b.rot[:,1]@(b.bind[2]-b.bind[1])
    height = b.bind[1,1]-.868
    approach = curve((0,bh.j[0,1]),(11,[.389,.80+height,-.129]),
                     (21,[.425,.845+height,-.104]),(33,[.415,.853+height,-.062]))
    b.j[:,1] = mix(mix(mix(bh.j[:,1],approach,ramp(0,7)),hips,ramp(10,34)),bf.j[:,1],ramp(96,124))
    advance = curve((0,0),(12,.018),(24,.078),(35,.117),(49,.107),
                    (56,.093),(74,.125),(93,.164),(106,.123),(119,0))
    b.j[:,1] += v(advance+.042*ramp(18,35)*(1-ramp(48,69)),.033*ramp(10,30)*(1-ramp(44,62)),
                  curve((0,0),(17,-.017),(27,-.046),(64,-.04),(84,-.024),(113,0)))
    b.update()
    for i,side in ((10,1),(13,-1)):
        step = ramp(9,26) if side==1 else ramp(20,35)
        toe = v(.46+.113*step,b.bind[i+2,1]+np.sin(step*np.pi)*.055+
                (.086 if side==1 else .052)*ramp(31,44),-.113-side*.21)
        b.chain(i,mix(bh.j[:,i+2],toe,step),v(-1,0,-side*(.42+side*.33*(1-ramp(0,36)))))
        b.rot[:,i+2] = qblend(bh.rot[:,i+2],axis('z',26*ramp(30,44))@facing,step)
        b.rot[:,i:i+3] = qblend(b.rot[:,i:i+3],bf.rot[:,i:i+3],ramp(33,46))
    b.update()


def grip(body,locked,fall,arm,wrist,pole,direction,palm,curl,enter,release):
    hand = arm+2
    knuckle = 16 if arm==4 else 17
    body.grip(arm,wrist,pole,direction,palm,curl)
    # Preserve finger curl relative to the palm throughout the regrip.
    def relative(take):
        return np.swapaxes(take.rot[:,hand],1,2)@take.rot[:,knuckle]
    fingers = follow(follow(relative(locked),relative(body),enter),relative(fall),release)
    for i in (arm,arm+1,hand):
        body.rot[:,i] = follow(follow(locked.rot[:,i],body.rot[:,i],enter),fall.rot[:,i],release)
    body.rot[:,knuckle] = body.rot[:,hand]@fingers


def arms(a,ah,af,b,bh,bf):
    # The right hand opens, slides to the near hip and closes again.
    belt = b.j[:,1]+b.rot[:,2]@[.015,.103,-.197-.5*(b.bind[4,2]-.287)]
    slide = ramp(0,22)
    belt = mix(ah.j[:,6]+(b.j[:,1]-bh.j[:,1]),belt,slide)+v(.014,.022,.039)*np.sin(slide[:,None]*np.pi)
    grip(a,ah,af,4,belt,v(-.1,-.69,.87+.15*ramp(8,28)),
         b.rot[:,2]@[-.26,-1,.3],b.rot[:,2]@[0,0,1],
         curve((0,72),(9,25),(26,67),(85,69),(106,14)),ramp(0,15),ramp(92,116))

    # The receiver drapes one arm over the shoulder, hand trailing behind.
    drape = a.j[:,4]+curve((0,[-.199,.014,.02]),(34,[-.167,.013,.082]),(46,[-.143,.019,.089]),
                           (55,[-.113,.054,.075]),(69,[-.094,.09,.071]),(85,[-.083,.09,.054]),
                           (97,[-.035,.237,.04]))
    slide = ramp(2,30)
    wrist = mix(bh.j[:,9]+(a.j[:,4]-ah.j[:,4]),drape,slide)+np.sin(slide[:,None]*np.pi)*[0,.127,.020]
    guide = curve((0,[.11,.35,.88]),(24,[.09,1,.39]),(46,[.14,1,.45]),
                  (55,[.2,.88,.43]),(70,[.17,.82,.49]),(80,[.11,.83,.55]))
    grip(b,bh,bf,7,wrist,guide,v(-1+slide*.39,-.38-.83*slide,-.26),[.18,-.59,-1],
         curve((0,64),(18,22),(60,34),(85,18)),ramp(1,16),ramp(84,114))

    # The other hand drops to the far hip, then swings clear during the arch.
    wrist = mix(a.j[:,1]+v(.095,.094,-.232),b.j[:,4]+v(.18,-.479,-.083),ramp(30,72))
    wrist = mix(wrist,b.j[:,4]+v(.14-.39*ramp(85,110),-.24+.30*ramp(88,113),-.523),ramp(65,93))
    grip(b,bh,bf,4,wrist,v(-.087,-.008,-1),v(-.57,-1,.131),[0,0,1],
         np.full(T.shape,38),ramp(0,18),ramp(98,119))

    # The lead's left hand circles behind the far shoulder to the neck.
    slide = ramp(1,34)
    hook = b.j[:,3]+v(-.113,-.126,.083)
    lift = a.bind[4,1]-1.4168
    via = curve((0,ah.j[0,9]),(9,[.348,1.11+lift,-.462]),(17,[.114,1.406+lift,-.509]),
                (24,[-.064,1.34+lift,-.5]),(34,[-.106,1.085+lift,-.28]))
    guide = curve((0,[.06,-.88,-.91]),(14,[-.08,-.61,-1]),(20,[-.34,-.24,-1]),
                  (25,[-.56,.26,-1]),(30,[.18,.45,-1]),(36,[.75,.47,-1]))
    grip(a,ah,af,7,mix(via,hook,ramp(20,34)),guide,
         v(-.55+.34*slide,.86-.91*slide,.25+.59*slide),v(0,.34+.46*slide,.55-.77*slide),
         curve((0,69),(10,20),(20,29),(33,72),(88,68),(105,21)),ramp(0,13),ramp(96,117))


def arc(body,joints,keys):
    span = np.arange(keys[0],keys[-1]+1)
    for i in joints:
        controls = Rotation.from_matrix(body.rot[keys,i])
        body.rot[span,i] = Slerp(keys,controls)(span).as_matrix()


def release(a,b):
    # Keep the shoulder moving in one arc across the vertical pole.
    arc(a,(4,5,6,16),[92,95,104,110,114])
    # The archived roll changes knee planes in two ticks. Carry the
    # thigh and shin through together while the lead turns onto one side.
    arc(a,(10,11),[175,193])
    lift = curve((171,0),(175,.22),(179,.79),(182,1),(186,.80),(193,0))
    a.rot[:,10] = axis('z',60*lift)@a.rot[:,10]
    a.rot[:,11] = axis('x',-37*lift)@a.rot[:,11]
    # Bend the knees into the drop, with a staggered kick after the hip turns.
    for i,side in ((10,1),(13,-1)):
        recoil = curve((91,0),(101,.12),(117,1),(124,.84),(129,.29),(144,0),clock=T-side*1.7)
        a.rot[:,i] = axis('z',(19+3*side)*recoil)@a.rot[:,i]
        a.rot[:,i+1] = axis('z',-9*recoil)@a.rot[:,i+1]
        a.rot[:,i+2] = axis('z',-6*recoil)@a.rot[:,i+2]
        trail = curve((99,0),(116,.53),(126,1),(137,.26),(150,0),clock=T-1.3*side)
        b.rot[:,i] = axis('z',(-15-6*side)*trail)@b.rot[:,i]
        b.rot[:,i+1] = axis('z',(7+4*side)*trail)@b.rot[:,i+1]


def suplexes(roster):
    for actor in roster.values():
        actor.strong_suplex = {name:[None,None] for name in roster}
    for lead in roster.values():
        for partner in roster.values():
            a,ah,af = sources(lead,partner,0)
            b,bh,bf = sources(partner,lead,1)
            load(a,ah,af)
            invert(a,b,bh,bf)
            arms(a,ah,af,b,bh,bf)
            release(a,b)
            lead.strong_suplex[partner.name][0] = a.track()
            partner.strong_suplex[lead.name][1] = b.track()
