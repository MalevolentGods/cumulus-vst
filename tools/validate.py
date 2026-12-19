"""Local and CI validation. Unregistered required cases always remain missing."""
import argparse
import json
import os
from pathlib import Path
import shlex
import signal
import subprocess
import sys
import time
import uuid

ROOT = Path(__file__).resolve().parents[1]
if __name__ == "__main__":
    sys.path.insert(0, str(ROOT))
from tools import evidence

CASES = json.loads((ROOT/"tests/cases.json").read_text())
BUILD = ROOT/"build"


def expand(profile):
    for item in CASES[profile]:
        if item.startswith("@"):
            yield from expand(item[1:])
        else:
            yield item


def select(profile, case=None, seed=None):
    names = list(expand(profile))
    if not names or len(names) != len(set(names)):
        raise ValueError("Empty or duplicate case list")
    if case is not None and case not in names:
        raise ValueError("Case outside selected profile")
    if seed is not None and not 0 <= seed < 2**32:
        raise ValueError("Expected unsigned 32-bit seed")
    seeds = CASES["seeds"] if seed is None else [seed]
    return [name + (f":{s}" if s is not None else "")
            for name in ([case] if case else names)
            for s in (seeds if name in CASES["random"] else [None])]


def complete(required, rows, identity, filtered):
    return (not filtered and bool(required) and set(required) == set(rows)
            and all(row.get("status") == "pass" and row.get("identity") == identity
                    for row in rows.values()))


def run(cmd, log, timeout=120, heartbeat=None):
    with log.open("w") as stream:
        start = time.monotonic()
        process = subprocess.Popen(cmd, cwd=ROOT, stdout=stream, stderr=subprocess.STDOUT,
                                   start_new_session=os.name != "nt")
        while process.poll() is None:
            elapsed = time.monotonic() - start
            gap = (time.time() - heartbeat.stat().st_mtime
                   if heartbeat and heartbeat.exists() else elapsed)
            if elapsed > timeout or (heartbeat and gap > 5):
                if os.name == "nt":
                    subprocess.run(["taskkill", "/T", "/F", "/PID", str(process.pid)])
                else:
                    os.killpg(process.pid, signal.SIGKILL)
                process.wait()
                raise TimeoutError(f"Watchdog expired, see {log}")
            time.sleep(.05)
        if process.returncode:
            raise RuntimeError(f"Exit {process.returncode}, see {log}")


def discover(scan):
    contents = scan/"Cumulus.vst3"/"Contents"
    binary = (contents/"x86_64-win"/"Cumulus.vst3" if os.name == "nt"
              else contents/"MacOS"/"Cumulus")
    if not binary.is_file() or not binary.stat().st_size or binary.is_symlink():
        raise FileNotFoundError(f"No staged module at {binary}")
    return binary


def prepare(folder, report):
    run(["cmake", "-S", ROOT, "-B", BUILD, "-DCMAKE_BUILD_TYPE=Release"],
        folder/"configure.log", 900)
    run(["cmake", "--build", BUILD, "--config", "Release", "--parallel", "12"],
        folder/"build.log", 900)
    try:
        report["candidate_hash"] = evidence.digest(discover(BUILD/"scan"))
    except FileNotFoundError:
        # Headless tests remain useful before the first module exists.
        pass


# Drivers receive a private directory so crashes and timeouts retain partial audio.
DRIVERS = {"compatibility": [sys.executable, "tools/compat.py"],
           "fixtures": [sys.executable, "tests/fixtures/generate.py"],
           "render": [sys.executable, "tests/fixtures/module_granular.py"],
           "core": [sys.executable, "tests/fixtures/granular.py"],
           "probe": [sys.executable, "tools/host/openstudio.py"],
           "module": [sys.executable, "tools/host/validate.py"],
           "validator": [sys.executable, "tools/host/validate.py"],
           "comparison": [sys.executable, "tools/compare.py"],
           "reference": [sys.executable, "tests/fixtures/reference.py",
                         BUILD/("reference_render.exe" if os.name=="nt" else "reference_render")]}


for diagnostic in ("extended-validator","lifecycle","diagnostics"):
    DRIVERS[diagnostic]=[sys.executable,"tools/host/diagnostics.py"]


def external(command, key, folder, row):
    case, _, seed = key.partition(":")
    out = folder/key.replace(":", "-")
    out.mkdir()
    row["artifacts"] = out.name
    stress = case in ("stress", "C6", "timing", "fragments")
    run([*command, out, case, seed], out/"driver.log",
        timeout=86400 if stress else 1800 if case=="diagnostics" else 300, heartbeat=out/"heartbeat" if stress else None)
    result = json.loads((out/"case.json").read_text())
    if result.get("status") not in ("pass", "fail", "missing"):
        raise ValueError("Invalid case status")
    if not isinstance(result.get("measurements"), list) or not isinstance(result.get("limits"), dict):
        raise ValueError("Incomplete case evidence")
    for field in ("measurements", "limits", "settings", "device", "driver", "daw",
                  "baseline_id", "error", "trace"):
        if field in result:
            row[field] = result[field]
    row["status"] = result["status"]
    return row["status"]


def execute(name, folder, report):
    case = name.partition(":")[0]
    if sys.platform=="darwin" and name in CASES["host"] and name!="probe":
        shared=folder/"integration"
        if not shared.exists():
            shared.mkdir()
            run([sys.executable,"tools/host/openstudio.py","--integration",shared],
                shared/"driver.log",timeout=600)
        data=json.loads((shared/"integration.json").read_text())
        if data["candidate"]!=report["candidate_hash"]:
            raise ValueError("Stale project trace")
        measures={"insertion":(2,"instances"),"automation":(data["live_points"],"queue points"),
                  "instances":(len(data["tracks"]),"independent captures"),
                  "bypass":(sum(t["bypass"] for t in data["tracks"]),"bypassed tracks"),
                  "reopen":(len(data["handoff"]["recalls"]),"observed recalls"),
                  "export":(data["wav"]["frames"],"stereo frames")}
        value,unit=measures[name]
        report["results"][name].update(artifacts="integration",trace="integration.json",
            daw=data["host"],measurements=[dict(value=value,unit=unit)],
            limits=dict(max_sample_error=1/32768),settings=dict(rate=44100,block=256))
        return "pass"
    if name=="core:42":
        run(["ctest","--test-dir",BUILD,"-C","Release","--no-tests=error",
             "--output-on-failure","-R","^(voice_quality|voice_[123]|module_voices|timing_intervals|spectral_bounds|spectral_schedule)$"],
            folder/"voices.log")
    if name=="stress":
        run(["ctest","--test-dir",BUILD,"-C","Release","--no-tests=error",
             "--output-on-failure","-R","^module_stress$"],folder/"stress.log",timeout=5)
        report["results"][name].update(settings=dict(rate=96000,block=64,instances=2,blocks=3000,
                                                      workload="dense granular smoke"))
        return "pass"
    if name in ("state","handoff","editor"):
        pattern={"state":"^(state_codec|module_state)$", "handoff":"^(module_recall|scheduler_edges)$",
                 "editor":"^(module_history|preset_files)$"}[name]
        run(["ctest","--test-dir",BUILD,"-C","Release","--no-tests=error",
             "--output-on-failure","-R",pattern],folder/(name+".log"))
        if name=="editor" and sys.platform=="darwin":
            run([BUILD/"module_host",BUILD/"scan/Cumulus.vst3","editor"],folder/"gestures.log")
        return "pass"
    if name=="ownership":
        run(["ctest","--test-dir",BUILD,"-C","Release","--no-tests=error",
             "--output-on-failure","-R","^(runtime_isolation|clock_alignment|capture_ring|scheduler_edges|granular_edges|motion|character)$"],
            folder/"engine.log")
    if name=="module":
        run(["ctest","--test-dir",BUILD,"-C","Release","--no-tests=error",
             "--output-on-failure","-R","^module_(granular|automation|motion|character|project|project_state)$"],folder/"granular.log")
    if case in DRIVERS:
        return external(DRIVERS[case], name, folder, report["results"][name])
    if name in ("tooling","ownership"):
        pattern = "^tooling$" if name=="tooling" else "^(session_defaults|Ownership|Banks|callback_traps)$"
        run(["ctest", "--test-dir", BUILD, "-C", "Release", "--no-tests=error",
             "--output-on-failure", "-R", pattern], folder/(name+".log"))
        return "pass"
    if name == "module":
        discover(BUILD/"scan")
    return "missing"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--profile", required=True, choices=["fast", "host", "full", "release"])
    parser.add_argument("--case")
    parser.add_argument("--seed", type=int)
    args = parser.parse_args()
    try:
        required = select(args.profile, args.case, args.seed)
    except ValueError as error:
        parser.error(str(error))
    filtered = args.case is not None or args.seed is not None
    folder = ROOT/"artifacts"/(time.strftime("%Y%m%d-%H%M%S-")+uuid.uuid4().hex[:8])
    folder.mkdir(parents=True)
    print(folder, flush=True)
    start = time.monotonic()
    report = evidence.metadata()
    report.update(profile=args.profile, filtered=filtered, required=required,
                  seeds=CASES["seeds"] if args.seed is None else [args.seed])
    failure = None
    try:
        prepare(folder, report)
    except (OSError, RuntimeError) as error:
        failure = str(error)
    identity = evidence.fingerprint(report)
    rows = report["results"] = {}
    for key in required:
        name, _, seed = key.partition(":")
        command = [sys.executable, "tools/validate.py", "--profile", args.profile, "--case", name]
        if seed:
            command += ["--seed", seed]
        row = rows[key] = dict(identity=identity, status="missing", measurements=[], limits={},
                               rerun=subprocess.list2cmdline(command) if os.name=="nt" else shlex.join(command))
        before = time.monotonic()
        try:
            if failure:
                row["error"] = failure
            else:
                row["status"] = execute(key, folder, report)
        except (RuntimeError, OSError, ValueError) as error:
            row.update(status="fail", error=str(error))
        row["elapsed_seconds"] = time.monotonic() - before
    passed = complete(required, rows, identity, False)
    report.update(status="pass" if passed else "fail", identity=identity,
                  profile_complete=complete(required, rows, identity, filtered),
                  elapsed_seconds=time.monotonic()-start)
    evidence.save(folder, report)
    return int(not passed)


if __name__ == "__main__":
    sys.exit(main())
