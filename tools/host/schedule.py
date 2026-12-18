"""Run after the Release build. Preserve every T019 trial, including failed peaks."""
import argparse
import hashlib
import json
from pathlib import Path
import platform
import subprocess
import time

ROOT = Path(__file__).resolve().parents[2]
BINARY = ROOT/"build/schedule_probe"
OUTPUT = ROOT/"artifacts/probe"
EXPECTED = {(rate, split, n, instances) for rate in (44100, 48000, 96000)
            for split in (1, 2, 4, 8, 16, 32, 63, 64)
            for n in {split, 64-split} if n for instances in (1, 2)}


def check_queue(trial):
    if [r["rate"] for r in trial["alignment"]] != [44100, 48000, 96000]:
        raise ValueError("Missing rate in buffer comparison")
    for r in trial["alignment"]:
        rate = r["rate"]
        if (r["matched_frames"] * 32000 < 12288 * rate or r["max_pending"] != 4
                or r["max_extra_work"] != 4 or r["direct_peak_frame"] <= 0
                or r["peak_frame"] != r["direct_peak_frame"] + 4
                or r["peak_frame"] + (rate+999)//1000 > round(.004*rate)):
            raise ValueError(f"Invalid stream comparison at {rate}")
    # Tiny fragments may hand work to a longer neighbor. Count incoming
    # and serviced boundaries independently over each complete split.
    totals = {}
    for r in trial["cells"]:
        key = r["rate"], r["split"], r["instances"]
        arrivals, serviced = totals.get(key, (0, 0))
        totals[key] = arrivals + r["input_hops"], serviced + r["stereo_hops"]
        tiny = r["frames"] <= 4
        first = 0 if r["frames"] == r["split"] else r["split"]
        if (r["first_input_frame"] != first or not 0 <= r["peak_conversions"] <= r["frames"] + 4
                or r["input_hops"] <= 0 or not 0 <= r["max_pending"] <= 4
                or not 1 <= r["peak_call"] <= r["calls"] or not 0 <= r["first_ns"] <= r["max_ns"]
                or not 0 <= r["queued_calls"] <= r["calls"]
                or tiny != (r["queued_calls"] > 0) or (not tiny and r["stereo_hops"] <= 0)):
            raise ValueError(f"Invalid queue diagnostics {key}")
    if any(counts != (128, 128) for counts in totals.values()):
        raise ValueError("Unmeasured transform boundary")


def check_trial(trial, paced, buffered, conversion=False):
    if (trial["paced"] is not paced or trial["smoke"] or trial["conversion_only"] is not conversion
            or not trial["sliced"] or trial.get("buffer_frames", 0) != (4 if buffered else 0)
            or trial["max_deferred"]+trial["slices_per_hop"] >= 1024
            or not trial["reference_match"] or trial["compared_frames"] < 12288
            or (trial["slices_per_hop"] != 0 if conversion else trial["slices_per_hop"] <= 1)):
        raise ValueError("Invalid schedule trial")
    if buffered:
        check_queue(trial)
    pending = EXPECTED.copy()
    failures = []
    for row in trial["cells"]:
        key = tuple(row[k] for k in ("rate", "split", "frames", "instances"))
        if key not in pending or (not buffered and not row["stereo_hops"]) or not row["non_boundary_calls"]:
            raise ValueError(f"Invalid or duplicate cell {key}")
        pending.remove(key)
        rate, _, frames, count = key
        if paced and (row["periods"] <= 0 or row["calls"] != row["periods"]*(2 if row["split"] == 32 else 1)
                      or not 0 <= row["interrupted_calls"] <= row["calls"]
                      or not isinstance(row["peak_interrupted"], bool) or row["max_wake_late_ns"] < 0):
            raise ValueError(f"Invalid pacing diagnostics {key}")
        limit = frames * 1e9 / rate * count
        if ((paced and row["late_periods"]) or not row["pass"] or row["misses"]
                or not 0 < row["p99_ns"] <= .20*limit
                or not row["p99_ns"] <= row["max_ns"] <= .35*limit):
            failures.append(row)
    if pending:
        raise ValueError(f"Missing cells {pending}")
    return failures


def summarize(trials, *, paced=False, buffered=False):
    if len(trials) != 3:
        raise ValueError("Expected three probe trials")
    failures = [dict(trial=i, **row) for i, trial in enumerate(trials, 1)
                for row in check_trial(trial, paced, buffered)]
    return {"pass": not failures and all(t["pass"] for t in trials), "failures": failures}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--paced", action="store_true", help="Use Mach time constraints for 64-frame periods")
    parser.add_argument("--buffered", action="store_true", help="Reserve four host frames for short fragments")
    options = parser.parse_args()
    paced, buffered = options.paced, options.buffered
    folder = OUTPUT/("schedule-"+str(time.time_ns()))
    folder.mkdir(parents=True)
    digest = hashlib.sha256(BINARY.read_bytes()).hexdigest()
    print(folder, flush=True)

    def run(name, *args):
        if hashlib.sha256(BINARY.read_bytes()).hexdigest() != digest:
            raise RuntimeError("Schedule probe changed during measurement")
        path = folder/(name+".json")
        with path.open("w") as log:
            cmd = [BINARY, *args]
            if buffered and name != "whole":
                cmd.append("--buffered")
            if paced:
                cmd.append("--paced")
            proc = subprocess.run(cmd, stdout=log, timeout=260 if paced else 60)
        data = json.loads(path.read_text())
        if proc.returncode != int(not data["pass"]):
            raise RuntimeError("Schedule probe did not complete")
        print(name, "failed cells", sum(not c["pass"] for c in data["cells"]), flush=True)
        return data

    control = run("conversion", "--conversion")
    whole = run("whole")
    trials = [run(f"sliced-{i}", "--sliced") for i in range(1, 4)]
    report = summarize(trials, paced=paced, buffered=buffered)
    conversion_failures = check_trial(control, paced, buffered, conversion=True)
    report.update(directory=str(folder), os=platform.platform(),
                  executable_sha256=digest, buffer_frames=4 if buffered else 0,
                  alignment=trials[0]["alignment"], conversion_failures=conversion_failures,
                  command="python3 tools/host/schedule.py"+(" --paced" if paced else "")+(" --buffered" if buffered else ""),
                  paced=paced, scope="T019 feasibility only",
                  schedule=("Four frames of fixed delay. Queue up to four inputs and render at most n+4 "
                            "frames on a longer call. " if buffered else "") +
                           "64 taps per direction, one output convolution per host frame. "
                           "Latch Position and Freeze every 1024 core frames. Advance one slice "
                           "of up to 112 loop iterations per core frame including the peak scan. "
                           "Skip at most 96 service slots for fragments of one or two frames. "
                           "Both channels finish before the next hop. No glitch in this probe.",
                  slices_per_hop=trials[0]["slices_per_hop"], compared_frames=trials[0]["compared_frames"],
                  whole_failed_cells=sum(not c["pass"] for c in whole["cells"]),
                  conversion_failed_cells=len(conversion_failures),
                  nominal_96000=[c for trial in trials for c in trial["cells"]
                                 if c["rate"] == 96000 and c["frames"] == 64])
    if conversion_failures or not control["pass"]:
        report["pass"] = False
    for path in (folder/"summary.json", OUTPUT/"schedule.json"):
        path.write_text(json.dumps(report, indent=2)+"\n")
    print(folder, "pass" if report["pass"] else "fail")
    return int(not report["pass"])


if __name__ == "__main__":
    raise SystemExit(main())
