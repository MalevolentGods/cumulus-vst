"""Deterministic 32 kHz reference stimuli, using only the standard library."""
from array import array
import hashlib
import json
from math import exp, sin, tau
from pathlib import Path
import sys
import wave

FIXTURES = Path(__file__).resolve().parent
SR = 32000
PEAK = int(32767*10**(-18/20))


def write(path, samples, channels):
    if sys.byteorder != "little":
        samples.byteswap()
    with wave.open(str(path), "wb") as stream:
        stream.setparams((channels, 2, SR, 0, "NONE", "not compressed"))
        stream.writeframes(samples.tobytes())
    return hashlib.sha256(path.read_bytes()).hexdigest()


def vocal():
    # A voiced harmonic source passes through changing nasal/vowel formants.
    formants = {"m": (260,1050,2100), "i": (300,2350,3100), "y": (320,2150,2850),
                "u": (330,820,2240), "l": (400,1200,2650), "a": (810,1250,2650)}
    score = [("me",165), ("you",220)]*4 + list(zip(
        ["la","lu","la","la","lu","la","lu","la","lu","la","la","lu"],
        [220,247,294,330,294,220,196,220,247,294,247,220]))
    samples = array("f", [0])*(8*SR)
    cues = []
    for n,(word,hz) in enumerate(score):
        start = n*.5 if n<8 else 4+(n-8)//3+(.0,.375,.625)[(n-8)%3]
        duration = .41 if n<8 else (.32,.2,.31)[(n-8)%3]
        cues.append(dict(word=word, start_s=start, end_s=start+duration, fundamental_hz=hz))
        a,b = {"me":"mi", "you":"yu"}.get(word, word)
        def weights(letter):
            return [(.1/k+sum(exp(-((k*hz-f)/115)**2) for f in formants[letter]))/k**.45
                    for k in range(1,26)]
        initial, final = weights(a), weights(b)
        phase = 0
        for j in range(int(duration*SR)):
            t = j/SR
            phase += tau*hz/SR*(1+.006*sin(tau*5*t))
            x = min(1,max(0,(t-.055)/.05))
            env = min(1,t/.02,(duration-t)/.055)
            samples[int(start*SR)+j] = env*sum(
                (u+x*(v-u))*sin(k*phase) for k,(u,v) in enumerate(zip(initial,final),1))
    scale = PEAK/max(map(abs,samples))
    sha = write(FIXTURES/"phrase.wav", array("h",(round(x*scale) for x in samples)), 1)
    meta = dict(sha256=sha, syllables=cues, source="generate.py vocal() harmonic synthesis",
                rights="Original synthetic test audio dedicated to the public domain (CC0-1.0). No samples.",
                channels="mono, dry", sample_rate=SR)
    (FIXTURES/"provenance.json").write_text(json.dumps(meta, indent=2)+"\n")


def material():
    with wave.open(str(FIXTURES/"phrase.wav")) as src:
        voice = array("h",src.readframes(src.getnframes()))
    if sys.byteorder != "little":
        voice.byteswap()
    phase = 0.
    for i,v in enumerate(voice):
        t = i/SR
        beat = i//8000
        local = i%8000/SR
        drum = sin(tau*(80,240,960)[beat%3]*local)*exp(-32*local)
        if beat in (0, 28, 29):
            drum = float(local==0)
        if beat==24:
            drum = sin(tau*1730*local)*exp(-20*local)
        if beat in (30,31):
            drum = 0
        hits = (0 if beat==29 else drum, 0 if beat==28 else drum*(1 if beat%2 else .65))
        phase += tau*(220 if t<2 else 440 if t<4 else 40+7800*(t-4))/SR
        chord = (220,277,330) if t<7 else (196,247,294)
        tone = sin(phase) if t<6 else sum(sin(tau*f*t) for f in chord)/3
        tones = (tone, .87*tone+.13*sin(tau*117*t))
        music = .6*sin(tau*chord[beat%3]*local)*sin(4*tau*local)**2+.4*drum
        yield hits, tones, (v/PEAK,music)


def generate(root):
    meta = json.loads((FIXTURES/"provenance.json").read_text())
    if hashlib.sha256((FIXTURES/"phrase.wav").read_bytes()).hexdigest()!=meta["sha256"]:
        raise ValueError("Changed vocal fixture")
    files = {}
    channels = [array("h") for _ in range(3)]
    for frame in material():
        for buf,(left,right) in zip(channels,frame):
            buf.extend((round(PEAK*left),round(PEAK*right)))
    for kind,buf in zip("HTP",channels):
        for layout in ("stereo","dual-mono"):
            name = f"{kind}-{layout}.wav"
            if layout=="dual-mono":
                buf[1::2] = buf[::2]
            files[name] = write(root/name,buf,2)
    pairs = [(a,b) for a in range(4) for b in range(4)]
    events = [(0,109,1),(3200,100,.85),(4800,102,.625),(6400,109,0),
              (6*SR,112,1),(6*SR+8000,112,0)]
    for i,(a,b) in enumerate(pairs):
        frame = 8000+i*8000
        events.extend([(frame,111,a/3),(frame+4000,111,b/3),
                       (frame,110,1),(frame+(1 if i%2 else 3900),110,0)])
    for lane in range(100,109):
        for frame,value in [(140000,0),(172000,1),(172032,0),(172064,1)]:
            events.append((frame,lane,value))
    automation = dict(version=1, rate=SR, frames=8*SR, points=sorted(events,key=lambda e:e[0]),
                      quality=[(200000+8000*i,i) for i in range(4)])
    path = root/"A.json"
    path.write_text(json.dumps(automation,indent=2)+"\n")
    files[path.name] = hashlib.sha256(path.read_bytes()).hexdigest()
    manifest = dict(files=files, rate=SR, prefill=8*SR, tail=60*SR, mode_pairs=pairs,
                    windows=dict(prefill=[0,8*SR], active=[8*SR,16*SR], tail=[16*SR,76*SR]),
                    source_sha256=meta["sha256"],
                    seeds=[dict(seed=s, initial_module_seed=1, module_preroll_frames=n,
                                input="H-stereo.wav", events=[e for e in automation["points"]
                                                             if e[0]<n and e[1]==110])
                           for s,n in [(1,0),(42,32000),(3735928559,64000)]],
                    channels=dict(H="alternating emphasis, L/R probes at 7/7.25s, bypass marker 6s",
                                  T="tone, right tagged at 117 Hz", P="left vocal, right musical passage",
                                  dual_mono="left duplicated"))
    (root/"manifest.json").write_text(json.dumps(manifest,indent=2)+"\n")
    return manifest


if __name__=="__main__":
    if sys.argv[1:] == ["--vocal"]:
        vocal()
    else:
        root = Path(sys.argv[1])
        data = generate(root)
        (root/"case.json").write_text(json.dumps(dict(
            status="pass", measurements=[dict(value=len(data["files"]),unit="files")],
            limits=dict(files=7), trace="manifest.json")))
