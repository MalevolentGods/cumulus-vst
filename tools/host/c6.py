"""Mac harness for the 96 kHz, 64-frame C6 workload."""
from array import array
from pathlib import Path
import hashlib
import json
import subprocess
import sys
import wave

ROOT=Path(__file__).resolve().parents[2]
HOST=ROOT/"build/benchmark_host"
PLUGIN=ROOT/"build/scan/Cumulus.vst3"
BINARY=PLUGIN/"Contents/MacOS/Cumulus"

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def run(folder):
    folder.mkdir(parents=True)
    fixtures=ROOT/"artifacts/fixtures"
    manifest=json.loads((fixtures/"manifest.json").read_text())["files"]
    identity=dict(host=digest(HOST),candidate=digest(BINARY),fixtures={})
    with (folder/"input.f32").open("wb") as stream:
        for name in "PHT":
            path=fixtures/(name+"-stereo.wav")
            if digest(path)!=manifest[path.name]:
                raise ValueError("Changed fixture")
            identity["fixtures"][name]=digest(path)
            with wave.open(str(path)) as wav:
                if wav.getparams()[:4]!=(2,2,32000,256000):
                    raise ValueError("Unexpected input")
                array("f",(v/32768 for v in array("h",wav.readframes(256000)))).tofile(stream)
    (folder/"identity.json").write_text(json.dumps(identity,indent=2))
    with (folder/"run.log").open("w") as log:
        subprocess.run([HOST,PLUGIN,"96000","0","2",folder],stdout=log,stderr=subprocess.STDOUT,
                       timeout=1850,check=True)
    if digest(BINARY)!=identity["candidate"] or digest(HOST)!=identity["host"]:
        raise ValueError("Changed binary")
    from journey import score_stress
    return score_stress(folder)

if __name__=="__main__":
    sys.exit(int(not run(Path(sys.argv[1]).resolve())))
