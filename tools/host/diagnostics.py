"""Isolated sanitizer builds and native lifetime checks. Never collect timing here."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from validate import BUILD, BUNDLE, SUFFIX, validate_log

ROOT=BUILD.parent


def command(out,name,argv,timeout=900):
    log=out/(name+".log")
    with log.open("w") as stream:
        subprocess.run(argv,cwd=ROOT,stdout=stream,stderr=subprocess.STDOUT,check=True,timeout=timeout)
    return log.read_text(errors="replace")


def windows_build(out,name,config,*options):
    folder=BUILD/name
    command(out,name+"-configure",["cmake","-S",ROOT,"-B",folder,"-G","Ninja",
        "-DCMAKE_BUILD_TYPE="+config,"-DSMTG_CREATE_MODULE_INFO=OFF",*options])
    targets=["Cumulus","module_host"]
    if name=="probes":
        targets.append("guard_test")
    command(out,name+"-build",["cmake","--build",folder,"--target",*targets,"--parallel","10"])
    return folder


def run(out,case):
    measures=[]
    def measure(n,unit):
        measures.append(dict(value=n,unit=unit))
    if case=="extended-validator":
        log=command(out,"validator",[BUILD/"bin/Release"/("validator"+SUFFIX),"-e",BUNDLE])
        count,rates=validate_log(log)
        (out/"unsupported.json").write_text(json.dumps(rates))
        measure(count,"SDK tests")
    elif case=="lifecycle":
        argv=[BUILD/("module_host"+SUFFIX),BUNDLE,"lifecycle"]
        log=command(out,"lifecycle",argv)
        if "100 module lifecycles completed" not in log:
            raise ValueError("Missing lifecycle count")
        measure(100,"load/process/unload cycles")
        if sys.platform=="darwin":
            log=command(out,"leaks",["leaks","--atExit","--",*argv])
            if not re.search(r": 0 leaks for 0 total leaked bytes",log):
                raise ValueError("Missing native teardown evidence")
            measure(0,"leaked bytes")
        else:
            folder=windows_build(out,"leaks","Debug")
            log=command(out,"leak-check",[folder/"module_host.exe",folder/"scan/Cumulus.vst3","lifecycle"])
            if "No retained Debug CRT allocations" not in log:
                raise ValueError("Missing Debug CRT evidence")
            measure(0,"retained Debug CRT allocations")
    elif case=="diagnostics":
        for san in (["address"] if os.name=="nt" else ["address","thread"]):
            folder=BUILD/san
            command(out,san+"-configure",["cmake","-S",ROOT,"-B",folder,
                    "-DCMAKE_BUILD_TYPE=Release","-DCUMULUS_SANITIZER="+san,"-DSMTG_CREATE_MODULE_INFO=OFF"])
            command(out,san+"-build",["cmake","--build",folder,"--config","Release",
                    "--target","Cumulus","module_host","spectral_extremes","--parallel","12"])
            log=command(out,san,["ctest","--test-dir",folder,"-C","Release","--no-tests=error",
                        "--output-on-failure","-R","^module_"])
            count=len(re.findall(r'Test\s+#\d+: module_\w+\s+\.+\s+Passed',log))
            if count<10:
                raise ValueError("Incomplete sanitizer coverage")
            measure(count,san+" module tests")
        if os.name=="nt":
            probes=windows_build(out,"probes","Release","-DCUMULUS_WINDOWS_PROBES=ON")
            command(out,"windows-traps",["ctest","--test-dir",probes,"--no-tests=error",
                "--output-on-failure","-R","^(callback_traps|module_(granular|history|project|project_state|voices|stress))$"])
        command(out,"traps",["ctest","--test-dir",BUILD,"-C","Release","--no-tests=error",
                             "--output-on-failure","-R","^(callback_traps|Banks|Ownership|module_project_state)$"])
    else:
        raise ValueError("Unsupported diagnostic")
    (out/"case.json").write_text(json.dumps(dict(status="pass",measurements=measures,limits=dict(errors=0))))


if __name__=="__main__":
    run(Path(sys.argv[1]),sys.argv[2])
