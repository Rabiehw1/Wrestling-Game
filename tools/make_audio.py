"""Render the game's original 22.05 kHz mono cues to big-endian PCM."""
from pathlib import Path
import numpy as np

RATE = 22050
DEST = Path(__file__).resolve().parent.parent / "assets"
rng = np.random.default_rng(406)

def span(seconds):
    return np.arange(round(RATE * seconds), dtype=np.float64) / RATE

def fade(t, attack=0.003, decay=0.2):
    return np.minimum(1, t / attack) * np.exp(-t / decay)

def noise(t):
    return rng.uniform(-1, 1, len(t))

def tone(freq, t):
    return np.sin(2 * np.pi * freq * t)

def midi(note):
    return 440 * 2 ** ((note - 69) / 12)

def kick():
    t = span(.31)
    phase = 2*np.pi*(43*t + 95*.029*(1-np.exp(-t/.029)))
    return (.78*np.sin(phase) + .14*noise(t)*np.exp(-t/.012)) * fade(t, .002, .067)

def snare():
    t = span(.24)
    n = noise(t)
    return (.63*(n-np.roll(n,1)) + .3*tone(174,t) + .21*tone(231,t)) * fade(t,.002,.057)

def cymbal():
    t = span(.15)
    n = noise(t)
    return (.51*(n-np.roll(n,2)) + .10*tone(3124,t)) * fade(t,.001,.036)

def place(dst, src, when, gain=1.0):
    start = round(when*RATE)
    count = min(len(src), len(dst)-start)
    if count > 0:
        dst[start:start+count] += gain * src[:count]

def write(name, signal, level=.89):
    peak = np.max(np.abs(signal))
    if peak:
        signal = signal * min(1.0, level/peak)
    (DEST / (name + ".pcm")).write_bytes(np.clip(signal*32767, -32768, 32767).astype(">i2").tobytes())

def ring_tone(note, length, heavy):
    t = span(length)
    f = midi(note)
    fundamental = (tone(f,t) + .24*tone(f*2,t) + .1*tone(f*3,t))
    if heavy:
        fundamental = np.tanh(2.35*(fundamental + .2*tone(f*1.5,t)))
    return fundamental*fade(t,.009,length*.54)*np.minimum(1,(length-t)/.032)

def theme(name, bpm, pattern, heavy):
    beat = 60/bpm
    loop = np.zeros(len(span(beat*16)))
    low, crash, hat = kick(), snare(), cymbal()
    for i in range(32):
        at = i*beat/2
        note = pattern[i % len(pattern)]
        if note:
            place(loop,ring_tone(note,beat*.66,heavy),at,.35)
            if i%4==0:
                place(loop,ring_tone(note+19,beat*1.4,not heavy),at,.095)
        if i%4 in ((0,3) if heavy else (0,)):
            place(loop,low,at,.75 if heavy else .66)
        if i%4==2:
            place(loop,crash,at,.44)
        place(loop,hat,at,.16 if i%2 else .22)
    write(name,np.tanh(loop*1.24))

theme("opening", 123, [36,36,0,36,39,0,43,39,34,34,0,34,41,0,39,31], True)
theme("volt", 136, [40,47,40,52,40,50,43,47,38,45,38,50,43,52,47,45], False)
theme("atlas", 96, [31,31,0,31,34,0,36,0,29,29,0,29,31,0,34,28], True)

# Band-limited crowd wash, plus individually delayed swells. No sampled voices.
t = span(8)
n = noise(t)
smooth = np.convolve(n,np.hanning(43)/np.hanning(43).sum(),"same")
roll = 0.68 + .22*tone(.50,t) + .10*tone(.875,t)
crowd = np.tanh(5.4*smooth)*.36*roll + .023*n
write("crowd",crowd,.58)

t = span(1.15)
bell = (tone(725,t)+.7*tone(1180,t)+.43*tone(1918,t)+.17*noise(t)*np.exp(-t/.022))*fade(t,.001,.30)
write("bell",bell)
write("strike",.68*snare())
write("slam",1.12*kick()+np.pad(.22*snare(),(0,len(kick())-len(snare()))))
theme("relampago", 152, [38,50,45,57,0,53,50,45,36,48,43,55,47,0,45,50], False)
theme("blaze", 144, [40,52,47,0,55,52,47,50,38,50,45,0,53,50,47,43], False)
theme("thunder", 108, [33,0,33,40,36,0,38,33,31,31,0,38,34,33,0,28], True)
