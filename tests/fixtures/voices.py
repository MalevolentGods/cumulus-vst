"""Feed the independent audited renderer the same input and controls as each voice."""
from pathlib import Path
import subprocess
import sys
import wave
from generate import generate


def controls(mode, q):
    # One row per 1 ms quantum. Separate a press from the sustained gate.
    position = .18 if q<3000 else .73
    size = .35 if q<4000 else .72
    pitch = [0,0,0,0,12,-12,0,0][q//1000]
    density = (.1,.5,.85,.4)[q//2000]
    texture = (.5,.28,.5,.72)[q//2000]
    trigger = q in (1000,1250,1750,3000,3250,3500,3750,4000,4250,4500)
    frozen = 3400<=q<6100
    gate = mode==3 and 3900<=q<4800
    if mode==3:
        position = (q//1000)%2
        frozen = 3800<=q<6900
        trigger = q==3900
    if mode==0:
        trigger=False
    return [position,size,pitch,density,texture,1,.35,0,0,int(frozen),int(trigger),int(gate)]


def render(root,build,seed="42"):
    root.mkdir(parents=True,exist_ok=True)
    generate(root)
    for mode,kind in enumerate("PPHT"):
        with wave.open(str(root/f"{kind}-stereo.wav")) as f:
            data=f.readframes(f.getnframes())
        for quality in range(4):
            name=root/f"V{mode}-{quality}"
            name.with_suffix(".pcm").write_bytes(data)
            with name.with_suffix(".params").open("w") as out:
                for q in range(8000):
                    print(*controls(mode,q),file=out)
            subprocess.run([build/"reference_render",name,seed,str(mode),str(quality)],
                           timeout=45,check=True)


if __name__=="__main__":
    render(Path(sys.argv[1]),Path(sys.argv[2]),*sys.argv[3:])
