"""Author the two sides of each grip together, in meters at 24 Hz.

The opening is a one-shot. Weight shifts and grip adjustments repeat.
Targets follow the other actor's moving joints, including on a mirror pick.
The console receives ordinary rotation keys, with no runtime IK.
"""
from dataclasses import dataclass

import numpy as np
from scipy.interpolate import PchipInterpolator
from scipy.spatial.transform import Rotation

from choreography import JOINTS, STYLES, finger, key, pose, sequence


KINDS = ('CollarTie', 'BodyLock', 'RearControl', 'WaistLock')
CATCH, CINCH = 5, 11


def reach(actor, rear):
    """Open outside the guard, then bring the high hand up and over."""
    style = STYLES[actor.name]
    ready = actor.clips['guard'][0]
    level = .21 if rear else 0
    open_hand = key(actor, pitch=5, turn=-style.twist-10, hips=(.027,-.02,0),
                    hands=((.405,1.224-.16*level,.359),(.38,1.326-.43*level,-.367)),curl=(26,23))
    catch = key(actor, pitch=9, turn=-style.twist-7, hips=(.052,-.057,.018),
                hands=((.528,1.456-level,.479),(.443,1.263-.96*level,-.443)),
                curl=(12,17),nod=7)
    return sequence((0,ready),(2,open_hand),(4,catch),(5,catch),(9,ready))


def vector(x,y,z):
    return np.stack(np.broadcast_arrays(x,y,z),axis=-1)


def unit(v):
    return v / np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1.e-10)


def mix(a,b,t):
    return a+(b-a)*t[:,None]


def frame(along,normal):
    d = unit(along)
    cross = unit(np.cross(d,normal))
    return np.stack([d,np.cross(cross,d),cross],axis=-1)


def turn(angles):
    return Rotation.from_euler('zyx',angles,degrees=True).as_matrix()


def align(a,b):
    a,b = unit(a),unit(b)
    cross = np.cross(a,b)
    angles = np.arctan2(np.linalg.norm(cross,axis=1),b@a)
    return Rotation.from_rotvec(unit(cross)*angles[:,None]).as_matrix()


def smooth(t):
    t = np.clip(t,0,1)
    return t*t*(3-2*t)


@dataclass
class Weight:
    catch: np.ndarray
    close: np.ndarray
    dip: np.ndarray
    drive: np.ndarray
    sway: np.ndarray
    load: np.ndarray
    wind: np.ndarray
    sweep: np.ndarray
    pull: np.ndarray
    brace: np.ndarray


def weight(strong):
    start = CINCH if strong else CATCH
    t = np.arange(start+43)
    settle = np.ones(len(t)) if strong else smooth(t/CATCH)
    close = smooth(t/CINCH) if strong else np.zeros(len(t))
    # Lead steps under the arms, sinks, then takes a little of the load.
    dip = np.sin(np.pi*close)**2
    # Pressure, resistance, a check to the side and a return to centre.
    phase = np.maximum(0,t-start)
    samples = PchipInterpolator([0,6,12,20,29,36,42],
        [[0,0,0,0],[.031,-.012,.023,3],[.047,-.029,.008,5],
         [-.016,.009,-.013,-2],[-.038,.031,.032,-5],
         [-.012,.014,.021,-3],[0,0,0,0]])(phase)
    # Lift over the guard once. In the hold the lead draws in first and
    # the other wrestler braces a few keys later. Rest at the loop seam.
    sweep = 4*settle*(1-settle)
    pull,brace = PchipInterpolator([0,2,8,13,19,26,32,39,42],
        [[0,0],[0,0],[1,.16],[.46,1],[-.23,.34],
         [.12,-.32],[.61,.52],[0,0],[0,0]])(phase).T
    return Weight(settle,close,dip,*samples.T,sweep,pull,brace)


class Body:
    def __init__(self,actor,w,receiving,rear):
        self.bind = b = actor.bind
        self.rot = r = np.tile(np.eye(3),(len(w.close),JOINTS,1,1))
        self.j = j = np.zeros((len(w.close),JOINTS,3))
        k,p = w.catch,w.close
        s = STYLES[actor.name]
        # Local +X points at the opponent in front ties. The two actors
        # share a forward axis in rear ties. +Z is the lead's right.
        self.sign = h = -1 if receiving and not rear else 1
        self.girth = b[4,2]-.287
        height = b[1,1]-s.drop-.048-.50*(b[4,1]-1.415)
        lean = 19 + (s.lean-9)*.42
        lateral = w.sway
        roll = 3 + w.wind*.4
        if rear:
            if receiving:
                x = .227-.032*k-.014*p+w.drive
                y = height+.034-.025*k-.072*p-w.load*.9
                z = lateral
                lean = 9+5*k+10*p+w.wind*.45
                twist = -16+9*p+w.wind
                roll = -4+w.wind*.32
            else:
                x = -.263+.027*k+.033*p+w.drive
                y = height+.01-.015*k-.124*p-.052*w.dip-w.load
                z = lateral+.056-.028*p
                lean = 11+4*k+10*p+w.wind*.47
                twist = 10-10*p+w.wind
                roll = 6+w.wind*.2
        elif receiving:
            x = .417-.058*k-.061*p+w.drive*.79
            y = height+.026-.032*k-.033*p-.78*w.load-.009*w.dip
            z = lateral-.068-.055*p
            lean = lean-3+5*k-9*p-w.wind*.63+1.6*w.load/.032
            twist = -6+4*p+w.wind
        else:
            x = -.43+.071*k+.119*p+w.drive*.91
            y = height+.036-.047*k-.139*p-.058*w.dip-w.load
            z = lateral+.056+.029*p
            lean = lean-2+5*k+3*p+w.wind*.67-1.3*w.load/.032
            twist = -7+.5*p+w.wind*(1-.53*p)
            roll = 2+2*p+w.wind*.4
        j[:,1] = vector(x,y,z)
        j[:,0] = vector(x,0,z)
        heading = np.diag([h,1,h])
        r[:,0] = heading
        r[:,1] = heading@turn(vector(0,-.4*twist,0*twist))
        r[:,2] = heading@turn(vector(-lean,-twist,roll))
        nod = 11+5*k+(18 if receiving and rear else 7)*p+w.wind*.62
        # Tuck past the opposite cheek on the way down. The two heads
        # go to opposite sides of the tie, even for equal-height actors.
        look = 9 if rear else -5-13*p
        cant = roll*.42 if rear else 13+7*p
        r[:,3] = heading@turn(vector(-nod,look+w.wind*.5,cant))
        for i,parent in [(2,1),(3,2),(4,2),(7,2),(10,1),(13,1)]:
            j[:,i] = j[:,parent]+r[:,parent]@(b[i]-b[parent])

        # Stagger the inside step and the trailing foot. Each sole clears
        # the canvas on the way in, then stays planted through the loop.
        for i,side in ((10,1),(13,-1)):
            width = s.width*.52+.118
            step = smooth(p*2.2-(.99 if side>0 else 0)-(.21 if receiving else 0))
            lift = .056*np.sin(np.pi*step)
            if rear:
                if receiving:
                    fx = .222+.131*side
                    fz = side*width
                    lift *= 0
                else:
                    fx = -.305-.112*side+(.137*step if side>0 else .052*step)
                    fz = side*(width+.105+.058*step)+.036
            else:
                # The two forward boots are on opposite sides of the tie.
                fx = h*(-.391-.132*side+(.10*step if side>0 else .078*step))
                fz = h*(side*(width+.038+(.105 if side>0 else -.065)*step)+.04)
            pole = .42 if rear else .42+(.33 if side>0 else -.33)*p
            self.chain(i,vector(fx,b[i+2,1]+lift,fz),vector(h,0,h*side*pole))
            r[:,i+2] = heading@turn(vector(0*step,-side*(10+6*step),0*step))

    def chain(self,i,tip,guide):
        """Two-link solve with a fixed pole plane and the original limb lengths."""
        b,r,j = self.bind,self.rot,self.j
        a,d = b[i+1]-b[i],b[i+2]-b[i+1]
        delta = tip-j[:,i]
        axis = unit(delta)
        plane = unit(np.cross(np.cross(axis,guide),axis))
        length = np.clip(np.linalg.norm(delta,axis=1),
                         abs(np.linalg.norm(a)-np.linalg.norm(d))+.002,
                         np.linalg.norm(a)+np.linalg.norm(d)-.002)
        run = (a@a-d@d+length**2)/(2*length)
        first = run[:,None]*axis+np.sqrt(np.maximum(0,a@a-run**2))[:,None]*plane
        last = length[:,None]*axis-first
        # Solve the hinge twist in the actor's own forward frame. A
        # world-space half turn here would spin the receiver's legs.
        facing = r[0,0]
        r[:,i] = facing@align(a,first@facing)
        r[:,i+1] = facing@align(d,last@facing)
        j[:,i+1] = j[:,i]+first
        j[:,i+2] = j[:,i+1]+last

    def grip(self,arm,wrist,pole,direction,palm,curl):
        self.chain(arm,wrist,pole)
        hand = arm+2
        knuckle,side = (16,1) if arm==4 else (17,-1)
        # Aim across the surface, then curl toward it. Rotating the wrist
        # with the forearm alone used to leave two flat, outstretched palms.
        distal = self.bind[knuckle]-self.bind[hand]
        hinge = np.array([-.109*side,.113*side,-.987])
        basis = frame(distal,np.cross(hinge,distal))
        hand_r = frame(direction,palm)@basis.T
        self.rot[:,hand] = hand_r
        self.rot[:,knuckle] = hand_r@finger(side,curl)
        self.j[:,knuckle] = self.j[:,hand]+hand_r@distal

    def track(self):
        return pose(self.rot,self.j[:,0],self.j[:,1])


def front(a,b,w):
    """Collar and elbow, then a level change into two underhooks."""
    k,p = w.catch,w.close
    tuck = smooth(p*1.45)
    # Clear the other elbow on the way under the arm for the body lock.
    under = 4*tuck*(1-tuck)
    sweep,pull,brace = w.sweep,w.pull,w.brace
    # Both hands carry the same small lift once locked at the belt.
    cinch = vector(-.012*pull,.031*pull-.019*brace,0)
    # Each right arm hooks the far side of the other wrestler's near trap.
    # Fit the elbows first, so that the checking hands have a moving target.
    for own,other in ((a,b),(b,a)):
        h = own.sign
        trap = other.j[:,7]*.68+other.j[:,3]*.32
        collar = trap+vector(h*(-.127+.174*k-.065*p),.105-.013*k,h*(.024+.085*(1-k)))
        if own is a:
            collar += vector(-.019*pull,.081*sweep-.014*pull,.109*sweep+.012*pull)
            belt = b.j[:,2]+vector(.159,.084,.125)+cinch
            wrist = mix(collar,belt,p)+vector(-.144*w.dip,0,.157*w.dip)
            elbow = -.52+.61*sweep-.63*pull+.28*brace-.28*p
            own.grip(4,wrist,vector(-.38*under,elbow-.72*under,1-.52*under),
                     vector(1,-.08-.48*k+.4*p-.26*sweep,-.32-1.94*p-.41*sweep),
                     vector(-.1,-1+p,-.22-p),16+46*k+6*p-42*w.dip-11*sweep+9*pull)
        else:
            wrist = collar+vector(-.051*p+.014*brace,.025*p+.042*sweep,-.037*p-.054*sweep)
            own.grip(4,wrist,vector(0,-.59-.37*sweep+.45*brace,-1),vector(-1,-.41,.44),
                     [-.1,-1,.1],20+41*k+4*p+8*brace)
    for own,other in ((a,b),(b,a)):
        h = own.sign
        tricep = .56*other.j[:,5]+.44*other.j[:,4]
        check = tricep+vector(-h*(.077+.074*(1-k)),-.092,-h*.064)
        if own is a:
            belt = b.j[:,2]+vector(.168,.046,-.071)+cinch
            wrist = mix(check,belt,tuck)+vector(-.041*w.dip,0,-.05*w.dip)
            own.grip(7,wrist,vector(0,-1+.47*sweep+.4*pull,-.81),
                     vector(1,.33-.27*tuck,.24+2.14*tuck),
                     vector(.09,1-tuck,.44+tuck),18+44*k+7*tuck+6*pull)
        else:
            # Catch the underside of the rising arm and turn the elbow out.
            check += vector(.051*sweep,-.057*sweep+.026*brace,.018*brace)
            over = a.j[:,4]+vector(-.018+.026*brace,.122+.012*brace,-.038)
            wrist = mix(check,over,tuck)+vector(.034*w.dip,.205*w.dip,.09*w.dip+.081*under)
            own.grip(7,wrist,vector(.41*under,-1+1.25*tuck+.56*brace-.22*pull,1),
                     vector(-1,.28-.72*tuck+.32*sweep,-.46),
                     vector(-.14,1-2*tuck,-.53),14+47*k-36*w.dip+8*brace)


def rear_control(a,b,w):
    """A waist and arm ride becomes a clasp with the receiver peeling at it."""
    k,p = w.catch,w.close
    sweep,pull,brace = w.sweep,w.pull,w.brace
    belt = b.j[:,1]+vector(.192+.55*b.girth-.008*pull,.146+.032*pull-.021*brace,0)
    # The receiver keeps a free right arm until the second hand comes across.
    lift = (1-p)*(.075*sweep+.108*brace-.069*pull)
    wrist = belt+vector(.197-.10*p-.44*lift,.375-.287*p+lift,.248-.099*p+.37*lift)
    b.grip(4,wrist,vector(0,-1+.53*brace,1),
           vector(.6-.73*p,.53-.97*p+2*lift,-1),[-1,0,0],31+34*k+6*brace)
    a.grip(7,belt+vector(.009,0,-.090-.044*(1-k)),vector(0,-.35+.35*pull,-1),
           vector(.23,-.12,1),[-1,0,.1],14+46*k+9*p+6*pull)
    tricep = .76*b.j[:,5]+.24*b.j[:,4]
    clasp = belt+vector(.04,.047,.061)
    wrist = mix(tricep+vector(-.103,.035,.097),clasp,p)+vector(-.025*w.dip,-.066*w.dip,.072*w.dip)
    a.grip(4,wrist,vector(0,-.56+.45*sweep-.49*pull+.22*brace-.56*w.dip,1),
           vector(1-.74*p,-.12,-.44-.56*p),
           vector(.25-1.25*p,-.3,-1+p),17+46*k+10*p-27*w.dip+6*pull)
    b.grip(7,a.j[:,9]+vector(.046,.079,-.04-.024*brace),vector(0,-.75+.47*brace,-1),
           vector(-.12,-.21,1),[-.5,-1,.13],23+40*k+9*brace)


def holds(roster):
    for actor in roster.values():
        actor.clinch = {name:{} for name in roster}
    for index,kind in enumerate(KINDS):
        rear = index>=2
        w = weight(index%2)
        for lead in roster.values():
            for partner in roster.values():
                a,b = Body(lead,w,False,rear),Body(partner,w,True,rear)
                (rear_control if rear else front)(a,b,w)
                lead.clinch[partner.name].setdefault(kind,[None,None])[0] = a.track()
                partner.clinch[lead.name].setdefault(kind,[None,None])[1] = b.track()
