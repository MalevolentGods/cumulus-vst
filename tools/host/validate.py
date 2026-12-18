"""Drive the SDK validator and two independent host processes."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys

BUILD = Path(__file__).resolve().parents[2]/"build"
BUNDLE = BUILD/"scan/Cumulus.vst3"
SUFFIX = ".exe" if os.name=="nt" else ""
CID = "7044BEB7D99844DD80E7D12F065A7357"


def validate_log(log):
    counts = re.findall(r"Result: (\d+) tests passed, (\d+) tests failed",log)
    if CID not in log.upper() or len(counts)!=1 or int(counts[0][0])==0 or int(counts[0][1]):
        raise ValueError("Missing Cumulus class or invalid validator counts")
    diagnostics = []
    for line in log.splitlines():
        if re.search(r"fail|unsupported|not supported",line,re.I):
            for rate in re.findall(r"([\d.]+)\s*Hz",line):
                if float(rate) in (44100,48000,96000):
                    raise ValueError(line)
                diagnostics.append(line.strip())
    return int(counts[0][0]), diagnostics


def run(root,case):
    if case=="validator":
        log = root/"validator.log"
        with log.open("w") as f:
            subprocess.run([BUILD/"bin/Release"/("validator"+SUFFIX),BUNDLE],
                           stdout=f,stderr=subprocess.STDOUT,check=True,timeout=90)
        count,diagnostics = validate_log(log.read_text(errors="replace"))
        (root/"unsupported.json").write_text(json.dumps(diagnostics,indent=2))
        return dict(measurements=[dict(value=count,unit="tests")],limits=dict(failures=0))
    subprocess.run(["ctest","--test-dir",BUILD,"-C","Release","-R","^callback_traps$",
                    "--output-on-failure","--no-tests=error"],check=True)
    for name in ("first","second"):
        (root/name).mkdir()
        subprocess.run([BUILD/("module_host"+SUFFIX),BUNDLE,root/name],check=True,timeout=30)
    for rate in (48000,96000):
        first = (root/"first"/f"{rate}.f32").read_bytes()
        if len(first)!=8*rate or first!=(root/"second"/f"{rate}.f32").read_bytes():
            raise ValueError("Nonrepeatable module output")
    return dict(measurements=[dict(value=2,unit="rates")],limits=dict(callback_violations=0))


if __name__=="__main__":
    root = Path(sys.argv[1])
    result = run(root,sys.argv[2])
    (root/"case.json").write_text(json.dumps(dict(status="pass",**result)))
