"""RiderSOS film: narration (neural female voice), timeline, music and sound effects.
   python video/build_audio.py            -> video/build/audio.wav + video/timeline.json
   The voice is synthesised (Microsoft Edge neural voice via edge-tts); the music is generated here.
SPDX-License-Identifier: MIT"""
import asyncio, json, os, subprocess, wave
import numpy as np
from scipy.signal import fftconvolve, butter, sosfilt
from scipy.io import wavfile
import edge_tts

SR = 48000
HERE = os.path.dirname(os.path.abspath(__file__))
B = os.path.join(HERE, "build"); V = os.path.join(B, "voice")
os.makedirs(V, exist_ok=True)
VOICES = ["en-US-AvaMultilingualNeural", "en-US-EmmaMultilingualNeural", "en-US-AriaNeural"]
RATE = "-6%"
INTRO, END_HOLD = 3.2, 5.0

# (id, silence before the line in seconds, text as it is spoken)
LINES = [
    ("n1", 0, "Every year, more than three hundred thousand people riding two-wheelers die on the world's roads."),
    ("n2", 0.55, "In India alone, about seventy-five thousand, in twenty twenty-two."),
    ("n3", 2.2, "A car can call for help by itself. Most motorcycles can't."),
    ("n4", 0.7, "India's Law Commission says at least half of road deaths could be avoided, with care in the first hour."),
    ("n5", 3.2, "This is Rider S O S. A crash-call unit for two-wheelers, running on Q N X."),
    ("n6", 0.5, "It detects the crash, gives the rider a few seconds to cancel, and then sends their location and medical details to their contacts."),
    ("n7", 2.6, "Here it is, running on the Q N X unit. Through the turns, the unit stays calm."),
    ("n8", 4.4, "Potholes. Hard braking. A dropped phone. Nothing."),
    ("n9", 3.0, "Now, a slide-out. The bike goes down, and the countdown starts."),
    ("n10", None, "No answer, so the unit asks the rider's phone to send the message."),
    ("n11", 3.6, "Under the hood, four Q N X processes, each with its own priority. The detector gets a CPU core to itself."),
    ("n12", 3.8, "It uses physics. In a turn, the force stays along the bike's own axis, so even a deep lean reads as upright. A bike on the road reads ninety degrees."),
    ("n13", 2.6, "A crash needs a trigger, and an outcome. A pothole never gives you both."),
    ("n14", 3.0, "Kill the detector in the middle of a crash, and the new one resumes from a checkpoint, and still raises the alarm. Five tests, five out of five."),
    ("n15", 3.0, "In simulation, sixteen hundred of sixteen hundred crashes were caught, with no false alarms in eighteen hundred normal rides. Simulated, not real crashes."),
    ("n16", 2.8, "It's a prototype. Next come real rides, and a dedicated unit on the bike."),
    ("n17", 2.4, "Rider S O S. Help, when the rider can't call."),
]

VOICE_FILTER = ("highpass=f=85,lowpass=f=13000,equalizer=f=220:t=q:w=1:g=1.5,equalizer=f=3200:t=q:w=1.3:g=1.8,"
                "acompressor=threshold=-21dB:ratio=2.6:attack=10:release=140:makeup=3,aresample=48000,aformat=channel_layouts=mono")


async def tts(text, path):
    last = None
    for v in VOICES:
        try:
            await edge_tts.Communicate(text, v, rate=RATE, pitch="+0Hz").save(path)
            return v
        except Exception as e:                      # try the next voice
            last = e
    raise last


def load_voice(line_id):
    mp3, wav = os.path.join(V, line_id + ".mp3"), os.path.join(V, line_id + ".wav")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", mp3, "-af", VOICE_FILTER, "-ar", str(SR), "-ac", "1", wav], check=True)
    sr, x = wavfile.read(wav)
    x = x.astype(np.float32) / 32768.0
    idx = np.where(np.abs(x) > 0.012)[0]
    a = max(0, idx[0] - int(0.06 * SR)); b = min(len(x), idx[-1] + int(0.14 * SR))
    return x[a:b]


def env_t(n, t0, t1, fi=1.2, fo=1.2):
    t = np.arange(n) / SR
    e = np.clip((t - t0) / fi, 0, 1) * np.clip((t1 - t) / fo, 0, 1)
    return (e * e * (3 - 2 * e)).astype(np.float32)


def sine(f, n, ph=0.0):
    return np.sin(2 * np.pi * f * np.arange(n) / SR + ph).astype(np.float32)


def pad(n, t0, t1, freqs, amp=1.0, fi=2.0, fo=2.0):
    out = np.zeros(n, np.float32)
    seg = np.arange(n) / SR
    for k, f in enumerate(freqs):
        for d, ph in ((-0.17, 0.3 * k), (0.0, 1.1 * k), (0.21, 2.2 * k)):
            out += sine(f + d, n, ph) * (0.34 if k == 0 else 0.26)
        out += sine(f * 2.0, n, k) * 0.05
    out *= 1 + 0.12 * np.sin(2 * np.pi * 0.11 * seg)
    return out * env_t(n, t0, t1, fi, fo) * amp / max(1, len(freqs) * 0.55)


def noise(n, seed):
    return np.random.default_rng(seed).standard_normal(n).astype(np.float32)


def bandpass(x, lo, hi):
    return sosfilt(butter(2, [lo, hi], btype="band", fs=SR, output="sos"), x).astype(np.float32)


def add_at(buf, snd, t):
    i = int(t * SR)
    if i < 0:
        snd = snd[-i:]; i = 0
    j = min(len(buf), i + len(snd))
    if j > i:
        buf[i:j] += snd[:j - i]


def hit(t, buf, amp=1.0):
    n = int(1.6 * SR); x = np.arange(n) / SR
    f = 34 + 52 * np.exp(-x * 5.5)
    body = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-x * 2.2)
    burst = bandpass(noise(n, 7), 60, 900) * np.exp(-x * 9) * 0.5
    add_at(buf, ((body + burst) * amp).astype(np.float32), t)


def whoosh(t, buf, dur=0.9, amp=0.55, up=True):
    n = int(dur * SR); x = np.linspace(0, 1, n)
    e = np.sin(np.pi * x) ** 2 if up else (np.sin(np.pi * x) ** 2)
    s = bandpass(noise(n, int(t * 100) + 3), 700, 6500) * e * amp
    add_at(buf, s.astype(np.float32), t - (dur * 0.65 if up else dur * 0.2))


def riser(t0, t1, buf, amp=0.7):
    n = int((t1 - t0) * SR); x = np.linspace(0, 1, n)
    f = 180 * (1 + 7 * x ** 2)
    tone = np.sin(2 * np.pi * np.cumsum(f) / SR) * 0.22
    nz = bandpass(noise(n, 11), 500, 9000) * (x ** 2.2) * 0.8
    add_at(buf, ((tone + nz) * x ** 1.5 * amp).astype(np.float32), t0)


def heartbeat(t0, t1, buf, amp=0.9, period=1.0):
    t = t0
    while t < t1:
        for k, dt in enumerate((0.0, 0.24)):
            n = int(0.3 * SR); x = np.arange(n) / SR
            s = np.sin(2 * np.pi * 52 * x) * np.exp(-x * 17) * (1.0 if k == 0 else 0.7)
            add_at(buf, (s * amp).astype(np.float32), t + dt)
        t += period


def pluck(t, f, buf, amp=0.3):
    n = int(1.3 * SR); x = np.arange(n) / SR
    s = (np.sin(2 * np.pi * f * x) + 0.35 * np.sin(2 * np.pi * 2 * f * x)) * np.exp(-x * 4.2)
    add_at(buf, (s * amp).astype(np.float32), t)


def reverb(x, wet=0.2, sec=1.7, seed=5):
    n = int(sec * SR); t = np.arange(n) / SR
    ir = noise(n, seed) * np.exp(-t * 3.4)
    ir = sosfilt(butter(2, 6500, btype="low", fs=SR, output="sos"), ir).astype(np.float32)
    ir /= np.sqrt((ir ** 2).sum()) + 1e-9
    return x * (1 - wet) + fftconvolve(x, ir)[:len(x)].astype(np.float32) * wet * 1.3


async def main():
    # ---- 1. narration
    voice = {}
    for lid, gap, text in LINES:
        p = os.path.join(V, lid + ".mp3")
        if not os.path.exists(p) or os.environ.get("REDO"):
            v = await tts(text, p)
        voice[lid] = load_voice(lid)
    dur = {k: len(v) / SR for k, v in voice.items()}

    # ---- 2. timeline (silence is part of the design)
    t = INTRO; lines = []
    for lid, gap, text in LINES:
        if lid == "n10":
            # the countdown plays in silence: the message line starts as the countdown ends
            crash_t = lines[-1]["start"] - 0.4 - 1.0 + 3.6 + 0.3          # filled below, see demo mapping
            gap = 99
        g = gap if gap is not None else 0
        if lid == "n10":
            t9 = lines[-1]["start"]
            g = max(2.0, (t9 - 1.0 + 14.4) - t)                           # demo frame 274 = 27.4 s, 3.5 s left on the countdown
        s = t + g
        lines.append({"id": lid, "text": text, "start": round(s, 3), "end": round(s + dur[lid], 3)})
        t = s + dur[lid]
    total = t + END_HOLD
    L = {l["id"]: l for l in lines}
    T9 = L["n9"]["start"]
    demo = {"seg1": {"t0": round(L["n7"]["start"] - 0.8, 3), "f0": 40, "t1": round(L["n7"]["start"] + 9.9, 3)},
            "seg2": {"t0": round(T9 - 1.0, 3), "f0": 130, "t1": round(L["n10"]["end"] + 3.2, 3)}}
    sec2 = demo["seg2"]
    at = lambda frame: round(sec2["t0"] + (frame - sec2["f0"]) / 10.0, 3)
    key = {"crash": at(165), "countdown": at(210), "dispatch": at(310), "total": round(total, 3),
           "whoosh": [round(L["n5"]["start"] - 0.5, 2), round(L["n7"]["start"] - 1.2, 2), round(demo["seg1"]["t1"], 2),
                      round(T9 - 1.6, 2), round(L["n10"]["end"] + 3.2, 2), round(L["n11"]["start"] - 0.9, 2),
                      round(L["n12"]["start"] - 0.7, 2), round(L["n13"]["start"] - 0.7, 2), round(L["n14"]["start"] - 0.7, 2),
                      round(L["n15"]["start"] - 0.7, 2), round(L["n16"]["start"] - 0.7, 2)]}
    json.dump({"lines": lines, "demo": demo, "key": key}, open(os.path.join(HERE, "timeline.json"), "w"), indent=1)
    print("total %.1f s" % total)
    for l in lines:
        print("%-4s %6.1f - %6.1f  (%.1f s)  %s" % (l["id"], l["start"], l["end"], l["end"] - l["start"], l["text"][:60]))
    if os.environ.get("TTS_ONLY"):
        return

    # ---- 3. mix
    n = int((total + 1.0) * SR)
    vo = np.zeros(n, np.float32)
    for l in lines:
        add_at(vo, voice[l["id"]], l["start"])
    vo = reverb(vo, wet=0.07, sec=0.9, seed=3)
    vo = vo / (np.abs(vo).max() + 1e-9) * 0.82

    mus = np.zeros(n, np.float32)
    S = {k: L[k]["start"] for k in L}; E = {k: L[k]["end"] for k in L}
    chords = {"Am": [110.0, 164.81, 220.0, 261.63, 329.63, 493.88], "F": [87.31, 130.81, 174.61, 220.0, 261.63, 329.63],
              "C": [130.81, 196.0, 261.63, 329.63, 392.0], "G": [98.0, 146.83, 196.0, 246.94, 293.66, 440.0]}
    mus += pad(n, 0.0, S["n5"] - 0.2, chords["Am"], 0.55, 3.0, 1.5)
    mus += pad(n, S["n5"] - 0.6, S["n7"] - 0.6, chords["F"], 0.85, 1.2, 1.8)
    mus += pad(n, S["n7"] - 1.4, key["crash"] - 0.3, chords["Am"], 0.75, 1.6, 0.6)
    mus += pad(n, key["crash"] - 0.2, key["dispatch"] + 0.3, [55.0, 82.41, 110.0], 0.9, 0.3, 1.5)
    mus += pad(n, key["dispatch"] - 0.2, S["n11"] - 0.2, chords["C"], 0.8, 1.2, 2.0)
    mus += pad(n, S["n11"] - 1.0, S["n13"], chords["F"], 0.7, 1.5, 1.5)
    mus += pad(n, S["n13"] - 1.5, S["n15"], chords["Am"], 0.7, 1.5, 1.5)
    mus += pad(n, S["n15"] - 1.5, S["n16"] + 1.0, chords["G"], 0.7, 1.5, 1.5)
    mus += pad(n, S["n16"] - 0.5, total + 0.8, chords["C"], 0.95, 1.5, 3.2)
    # soft pulse under the demo and the technical part
    for a, b, ch in ((S["n7"] + 0.5, key["crash"] - 2.2, "Am"), (S["n11"], S["n16"] - 1.0, "F")):
        t = a; k = 0; seq = chords[ch]
        while t < b:
            pluck(t, seq[(k * 2) % len(seq)] * (2 if k % 4 else 4), mus, 0.075); t += 0.5; k += 1
    # tension and release around the crash
    riser(S["n9"] - 0.3, key["crash"], mus, 0.7)
    hit(key["crash"], mus, 1.1)
    heartbeat(key["crash"] + 1.4, key["dispatch"] - 0.1, mus, 0.85, 1.0)
    hit(S["n5"] - 0.35, mus, 0.75)
    hit(S["n17"] - 0.2, mus, 0.5)
    hit(key["dispatch"], mus, 0.4)
    for w in key["whoosh"]:
        whoosh(w, mus, 0.9, 0.5)
    mus = reverb(mus, wet=0.26, sec=2.0, seed=9)
    mus = mus / (np.abs(mus).max() + 1e-9) * 0.38
    # sidechain: music dips under the voice
    env = np.abs(vo)
    sos = butter(2, 4.0, btype="low", fs=SR, output="sos")
    env = np.clip(sosfilt(sos, env) / 0.06, 0, 1)
    mus *= (1 - 0.55 * env).astype(np.float32)

    L_ = vo * 0.98 + mus
    R_ = np.roll(vo, 7) * 0.98 + np.roll(mus, 211) * 0.97
    st = np.stack([L_, R_], 1)
    st = np.tanh(st * 1.05) / 1.05
    st[: int(0.15 * SR)] *= np.linspace(0, 1, int(0.15 * SR))[:, None]
    fo = int(2.2 * SR); st[int(total * SR) - fo:int(total * SR)] *= np.linspace(1, 0, fo)[:, None]
    st = st[: int(total * SR)]
    wavfile.write(os.path.join(B, "audio.wav"), SR, (np.clip(st, -1, 1) * 32767).astype(np.int16))
    print("audio.wav written")

asyncio.run(main())
