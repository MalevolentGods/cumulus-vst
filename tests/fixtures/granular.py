"""Use separate reference processes for each granular comparison."""
import json
from pathlib import Path
import subprocess
import sys
import wave
from generate import generate

root, case, seed = sys.argv[1:]
root = Path(root)
build = Path(__file__).resolve().parents[2]/'build'
fixtures = root.parent/'fixtures'
if not (fixtures/'P-stereo.wav').is_file():
    fixtures.mkdir(exist_ok=True)
    generate(fixtures)

def controls(name, q):
    values = [.2,.4,0,.2,.5,.45,.35,0,0,0,0,0]
    if name.startswith('G2'):
        values[5] = 1
        values[9] = int(1500 <= q < 6500)
        values[0] = .1 if q<3000 else .68
        values[1] = .25 if q<3500 else 1
        values[2] = [0,0,-12,0,12,-48,48,0][q//1000]
    if name.startswith('G3'):
        values[9] = int(q>=1200)
        values[3] = [0,.1,.25,.47,.5,.53,.75,.9,1,1][q//800]
        values[10] = int(q in (3100,3750,4550))
        values[11] = int(3750<=q<3900)
    if name.startswith('G4'):
        values[4] = [0,.5,.749,.75,.751,1,.5,.5][q//1000]
        lane = [5,6,7,8][q//2000]
        values[lane] = (q%2000)/1999
        values[9] = int(5400<=q<6300)
    return values

prefixes = []
for name, source in [('G1','P-stereo'),('G1mono','P-dual-mono'),('G2','P-stereo'),
                     ('G3','T-stereo'),('G4','H-stereo')]:
    path = root/name
    prefixes.append(path)
    with wave.open(str(fixtures/(source+'.wav'))) as stream:
        path.with_suffix('.pcm').write_bytes(stream.readframes(stream.getnframes()))
    with path.with_suffix('.params').open('w') as f:
        for q in range(8000):
            print(*controls(name,q), file=f)
    subprocess.run([build/'reference_render', path, seed,'0','0'],check=True,timeout=30)
subprocess.run([build/'granular_test',seed,*prefixes],check=True,timeout=60)
(root/'case.json').write_text(json.dumps(dict(status='pass',measurements=[
    dict(value=len(prefixes),unit='paired renders'),dict(value=60,unit='drain seconds')],
    limits=dict(relative_error_power=1e-6,rng_mismatches=0,dropped_at_capacity=0))))
