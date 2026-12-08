# Generates Hlasivka's built-in soundboard sounds (all synthesized from scratch, no samples). Run: python3 tools_gen_sounds.py
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, lfilter
SR = 48000
rng = np.random.default_rng(7)
def t(d): return np.arange(int(SR * d)) / SR
def env(n, a=0.005, r=0.1):
    e = np.ones(n); na, nr = int(a * SR), int(r * SR)
    if na: e[:na] = np.linspace(0, 1, na)
    if nr: e[-nr:] *= np.linspace(1, 0, nr)
    return e
def bp(x, lo, hi, o=2): b, a = butter(o, [lo / (SR / 2), hi / (SR / 2)], 'band'); return lfilter(b, a, x)
def lp(x, f, o=2): b, a = butter(o, f / (SR / 2)); return lfilter(b, a, x)
def hp(x, f, o=2): b, a = butter(o, f / (SR / 2), 'high'); return lfilter(b, a, x)
def saw(f, tt): return 2 * ((f * tt) % 1) - 1
def save(name, x):
    x = x / (np.max(np.abs(x)) + 1e-9) * 0.89
    wavfile.write(f'app/resources/sounds/{name}.wav', SR, (x * 32767).astype(np.int16))
def cat(*xs): return np.concatenate(xs)
def sil(d): return np.zeros(int(SR * d))

# Air horn: three detuned saw blasts through a horn-like band-pass
def blast(d):
    tt = t(d); x = sum(saw(f, tt) for f in (466, 470, 554, 558, 698))
    x = bp(x, 400, 3200) * env(len(tt), 0.01, 0.05)
    return np.tanh(x * 2)
save('airhorn', cat(blast(0.22), sil(0.05), blast(0.22), sil(0.05), blast(0.9)))

# Rimshot + crash ("ba-dum-tss")
def tom(f, d=0.18):
    tt = t(d); return np.sin(2 * np.pi * f * tt * (1 - 0.3 * tt / d)) * np.exp(-tt * 18)
def crash(d=1.2):
    tt = t(d); return hp(rng.standard_normal(len(tt)), 5000) * np.exp(-tt * 3.2) * 0.6
save('badumtss', cat(tom(190), sil(0.05), tom(140), sil(0.12), crash() + np.pad(tom(260, 0.05) * 0.5, (0, int(SR * 1.2) - int(SR * .05)))))

# Applause: many short filtered clap bursts with a swell
n = int(SR * 3.0); x = np.zeros(n)
for _ in range(900):
    pos = int(rng.uniform(0, n - 2000)); c = rng.standard_normal(1600) * np.exp(-np.arange(1600) / 180)
    x[pos:pos + 1600] += c * rng.uniform(0.3, 1)
x = bp(x, 700, 6000) * env(n, 0.4, 1.0)
save('applause', x)

# Sad trombone: four descending notes, the last one wobbling
def bone(f, d, wob=0):
    tt = t(d); ff = f * (1 + (0.02 * np.sin(2 * np.pi * 6 * tt) if wob else 0))
    ph = 2 * np.pi * np.cumsum(ff) / SR
    x = sum(np.sin(k * ph) / k for k in range(1, 9))
    return lp(x, 1800) * env(len(tt), 0.03, 0.08)
save('sadtrombone', cat(bone(293.7, 0.42), bone(277.2, 0.42), bone(261.6, 0.42), bone(246.9, 1.3, 1)))

# Ta-da fanfare: quick pickup into a bright major chord
def brass(fs, d):
    tt = t(d); x = sum(saw(f, tt) + saw(f * 1.003, tt) for f in fs)
    return lp(x, 3500) * env(len(tt), 0.01, min(0.3, d / 2))
save('tada', cat(brass([523.3], 0.12), sil(0.02), brass([523.3, 659.3, 784.0, 1046.5], 1.2)))

# Crickets: chirp trains of a 4.5 kHz tone
n = int(SR * 3); x = np.zeros(n); tt = np.arange(n) / SR
for start in np.arange(0.1, 2.8, 0.55):
    for k in range(4):
        s = int((start + k * 0.045) * SR); m = int(0.03 * SR)
        x[s:s + m] += np.sin(2 * np.pi * 4500 * tt[:m]) * np.hanning(m)
save('crickets', x * 0.6)

# Correct ding: two bell partials
tt = t(1.4)
ding = sum(a * np.sin(2 * np.pi * f * tt) * np.exp(-tt * d) for f, a, d in ((1318.5, 1, 3), (2637, .4, 5), (3955, .2, 7)))
save('ding', cat(ding[:int(SR * .18)], ding * 1.0))

# Wrong buzzer
tt = t(0.9); save('buzzer', np.tanh(3 * (saw(110, tt) + saw(116, tt))) * env(len(tt), 0.01, 0.1) * 0.6)

# Boing: a pitch-swept spring
tt = t(0.8); f = 180 + 300 * np.exp(-tt * 6) * (1 + 0.5 * np.sin(2 * np.pi * 14 * tt))
save('boing', np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-tt * 3.5))

# Laser pew pew
def pew():
    tt = t(0.22); f = 2400 * np.exp(-tt * 14) + 200
    return np.sign(np.sin(2 * np.pi * np.cumsum(f) / SR)) * np.exp(-tt * 9) * 0.5
save('laser', cat(pew(), sil(0.06), pew()))

# Drum roll ending in a hit
n = int(SR * 2.2); x = np.zeros(n)
for i, pos in enumerate(np.arange(0, 1.8, 0.035)):
    s = int(pos * SR); m = int(0.06 * SR)
    x[s:s + m] += bp(rng.standard_normal(m), 150, 4000) * np.exp(-np.arange(m) / (SR * .015)) * (0.3 + 0.7 * pos / 1.8)
s = int(1.85 * SR); hit = crash(0.35)[: n - s]; hit[: int(SR * 0.3)] += tom(120, 0.3) * 1.5
x[s:s + len(hit)] += hit
save('drumroll', x)

# Record scratch
tt = t(0.6); speed = np.sin(2 * np.pi * 3.3 * tt) * 900 + 200
save('scratch', bp(rng.standard_normal(len(tt)), 300, 3000) * (0.4 + 0.6 * np.abs(np.sin(np.cumsum(speed) / SR * 2 * np.pi * 0.25))) * env(len(tt), 0.005, 0.08))

# Whoosh
tt = t(0.9); x = rng.standard_normal(len(tt)); centre = 400 + 3000 * np.sin(np.pi * tt / 0.9)
y = np.zeros_like(x)
for i in range(0, len(x), 1200):
    seg = x[i:i + 2400]; y[i:i + len(seg)] += bp(seg, max(100, centre[i] * .6), min(20000, centre[i] * 1.6)) * np.hanning(len(seg))
save('whoosh', y * np.sin(np.pi * tt / 0.9))

# Deep boom
tt = t(1.6); f = 55 * (1 + 2 * np.exp(-tt * 25))
save('boom', np.tanh(2.5 * np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-tt * 2.2)) + lp(rng.standard_normal(len(tt)), 200) * np.exp(-tt * 12) * 0.5)

# Suspense sting: dun dun duuun
def dun(f, d):
    tt = t(d); x = sum(saw(f * m, tt) for m in (1, 1.5, 2.0, 1.004))
    return lp(x, 1200) * env(len(tt), 0.01, 0.15)
save('suspense', cat(dun(98, 0.28), sil(0.08), dun(92.5, 0.28), sil(0.08), dun(87.3, 1.4)))
print('ok')
