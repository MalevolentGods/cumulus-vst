"""Replay the phrase from a fresh seed-1 module, with the manifest pre-roll."""
from array import array
import json
from pathlib import Path
import subprocess
import sys
import wave
from generate import generate

repo = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(repo))
from tools import compare
from tools.host.openstudio import replay

root,case,seed = sys.argv[1:]
root=Path(root).resolve()
fixtures=root.parent/"fixtures"
if not (fixtures/"manifest.json").is_file():
    fixtures.mkdir(exist_ok=True)
    generate(fixtures)
manifest=json.loads((fixtures/"manifest.json").read_text())
roll=next(s for s in manifest["seeds"] if s["seed"]==int(seed))
n=roll["module_preroll_frames"]

def read(name,frames):
    with wave.open(str(fixtures/name)) as f:
        return array("h",f.readframes(frames))

pcm=read("H-stereo.wav",n)+read("P-stereo.wav",8*32000)
prefix=root/"phrase"
prefix.with_suffix(".pcm").write_bytes(pcm.tobytes())
edges={frame:value for frame,_,value in roll["events"]}
with prefix.with_suffix(".params").open("w") as stream:
    for i in range(len(pcm)//64):
        start=any(value and frame//32==i for frame,value in edges.items())
        gate=next((value for frame,value in reversed(list(edges.items())) if frame<=32*i),0)
        print(.2,.4,0,.2,.5,.45,.35,0,0,0,int(start),gate,file=stream)

subprocess.run([repo/"build/reference_render",prefix,"1","0","0"],check=True)
ref=array("h",prefix.with_suffix(".out").read_bytes())
def convert(buf,c):
    return compare.resample([v/32768 for v in buf[c::2]],32000,44100)
samples=array("f",(v for pair in zip(convert(pcm,0),convert(pcm,1)) for v in pair))
samples.extend([0.]*352)
blocks,extra=divmod(len(samples)//2,128)
timeline=[(round(frame*44100/32000),value) for frame,value in edges.items()]
lines=[]
for pos in range(0,len(samples)//2,128):
    size=min(128,len(samples)//2-pos)
    events=[f"110 {frame-pos} {value}" for frame,value in timeline if pos<=frame<pos+size]
    lines.append(str(size)+" "+" ".join(events))
actual=replay(root,"phrase",samples,"\n".join(lines)+"\n")
metrics=[]
for c in (0,1):
    begin=n*44100//32000
    x=convert(ref,c)[begin:]
    y=actual[352+c+2*begin::2]
    delta=compare.db(compare.rms(y)/compare.rms(x))
    metrics.append(dict(channel=c,value=delta,unit="dB",transition=compare.transition_ok(x,y,44100)))
    if not metrics[-1]["transition"]:
        pair=root/f"review-{c}"
        pair.mkdir(exist_ok=True)
        compare.excerpts(pair,x,y,44100,[(0,len(x))])
passed=all(abs(m["value"])<=1 and m["transition"] for m in metrics)
result=dict(status="pass" if passed else "fail",measurements=metrics,settings=roll,
            limits=dict(level_db=1,step_db=1,jump=.05),trace="phrase.trace")
(root/"case.json").write_text(json.dumps(result,indent=2))
print(result)
