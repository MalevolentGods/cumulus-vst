"""Absolute limits are independent from approval and baseline comparisons.

`evaluate` scores one complete module matrix trial (tools/host/performance.py)
together with memory evidence and a reviewed baseline. Every check fails
closed: missing, filtered, mismatched or unreviewed evidence never qualifies.
"""
import argparse
import json
import math
from pathlib import Path
import sys

if not __package__:
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]))

MiB=1024**2
RATES=(44100,48000,96000)
# Plan, qualification matrix and budgets.
P99,PEAK=.20,.35
OWNED,EDITOR,STATE,GROWTH=16*MiB,32*MiB,512*1024,MiB
REGRESSION=dict(p99_ns=1.10,max_ns=1.15,seconds_per_audio_second=1.10)
OWNED_REGRESSION=1.05
PROTOCOL="v1"


def budget(row):
    try:
        if not all(math.isfinite(v) and v>=0 for v in row.values()):
            return False
        n=row["instances"]
        frames=row["frames"]
        rate=row["rate"]
        if n not in (1,2) or rate not in RATES or frames<=0:
            return False
        deadline=1e6*frames/rate
        return (0<row["p99"]<=P99*deadline*n and row["p99"]<=row["maximum"]<=PEAK*deadline*n
                and row["reported"]==round(.004*rate) and abs(row["measured"]-row["reported"])<=1
                and row["owned"]<=OWNED and row["editor"]<=EDITOR
                and row["state"]<=STATE and row["private_growth"]<=GROWTH
                and all(row[k]==0 for k in ("misses","dropouts","leaks","nonfinite","hangs","crashes","allocs","frees")))
    except (KeyError,TypeError,ValueError):
        return False


def reviewed(record,identity,protocol):
    return bool(identity and protocol and record.get("identity")==identity and
                record.get("protocol")==protocol and record.get("approved") is True and
                record.get("reviewer") and record.get("trials")==["pass"]*3 and record.get("unresolved")==[])


def _cases():
    from tools.host.performance import cases
    return list(cases())


def _key(cell):
    return "-".join(map(str,cell))


def _number(v):
    return isinstance(v,(int,float)) and not isinstance(v,bool) and math.isfinite(v) and v>=0


def metrics(row):
    """Comparable values of one cell, as stored in a baseline."""
    values={}
    for scope,m in (row.get("period") or {}).items():
        if "max_ns" in m:
            values[f"period/{scope}/max_ns"]=m["max_ns"]
    for side,part in enumerate(row["parts"]):
        for scope,m in part.items():
            if scope=="frames":
                continue
            for field in REGRESSION:
                if field in m:
                    values[f"{side}/{scope}/{field}"]=m[field]
    return dict(latency=row["latency"],values=values)


def timing(cell,row):
    """One record per actual-size part and scope. Each is scored against its own frame count."""
    rate,block,_,count,_,_,kind=cell
    live=kind=="real-time"
    split=live and not block
    records=[]
    for side,part in enumerate(row["parts"]):
        frames=part["frames"]
        scopes=("a","b","pair") if count==2 else ("a",)
        if set(part)!=set(scopes)|{"frames"} or not isinstance(frames,int) or frames<=0:
            raise ValueError("Missing or unexpected scope")
        for scope in scopes:
            m=part[scope]
            rec=dict(cell=_key(cell),kind=kind,rate=rate,frames=frames,side=side,scope=scope,
                     instances=2 if scope=="pair" else 1)
            if live:
                d=frames*1e9/rate
                f=rec["instances"]
                rec.update(_live(m,d,f,peak=not split))
            else:
                v=m.get("seconds_per_audio_second")
                if not _number(v) or v<=0:
                    raise ValueError("Missing offline throughput")
                rec.update(seconds_per_audio_second=v,passed=True)
            records.append(rec)
    if split:
        # Amended plan: split peaks and misses are judged against the whole 64-frame period.
        period=row.get("period")
        scopes=("a","b","pair") if count==2 else ("a",)
        if not isinstance(period,dict) or set(period)!=set(scopes):
            raise ValueError("Missing period telemetry")
        for scope in scopes:
            if period[scope].get("frames")!=64:
                raise ValueError("Wrong period size")
            f=2 if scope=="pair" else 1
            rec=dict(cell=_key(cell),kind=kind,rate=rate,frames=64,side="period",scope=scope,instances=f)
            rec.update(_live(period[scope],64e9/rate,f,peak=True))
            records.append(rec)
    return records


def _live(m,d,f,peak):
    fields=("p99_ns","max_ns","cold_ns")+(("misses",) if peak else ())
    if not all(_number(m.get(k)) for k in fields):
        raise ValueError("Missing timing telemetry")
    out=dict(p99_ns=m["p99_ns"],max_ns=m["max_ns"],cold_ns=m["cold_ns"],
             p99_fraction=m["p99_ns"]/d,max_fraction=m["max_ns"]/d)
    ok=m["p99_ns"]<=m["max_ns"] and m["cold_ns"]<=m["max_ns"] and m["p99_ns"]<=P99*d*f
    if peak:
        out["misses"]=m["misses"]
        ok=ok and m["misses"]==0 and m["max_ns"]<=PEAK*d*f
    out["passed"]=bool(ok)
    return out


def _memory(memory,manifest,failures):
    if not isinstance(memory,dict):
        failures.append("memory: missing evidence")
        return None
    if memory.get("candidate")!=manifest.get("candidate") or memory.get("machine")!=manifest.get("machine"):
        failures.append("memory: candidate or machine mismatch")
    n=memory.get("instances")
    owned,growth=memory.get("owned"),memory.get("private_growth")
    if (n not in (1,2) or not isinstance(owned,list) or not isinstance(growth,list)
            or len(owned)!=n or len(growth)!=n
            or not all(_number(v) for v in owned+growth+[memory.get(k) for k in ("editor","state")])):
        failures.append("memory: incomplete evidence")
        return None
    if max(owned)>OWNED:
        failures.append("memory: owned processor memory over 16 MiB")
    if memory["editor"]>EDITOR:
        failures.append("memory: editor allocations over 32 MiB")
    if memory["state"]>STATE:
        failures.append("memory: state over 512 KiB")
    if max(growth)>GROWTH:
        failures.append("memory: private growth over 1 MiB per instance")
    for k in ("leaks","allocs","frees"):
        if memory.get(k)!=0:
            failures.append(f"memory: {k} not zero")
    return max(owned)


def evaluate(manifest,rows,memory,baseline):
    failures=[]
    required=_cases()
    selection=[tuple(c) for c in (manifest or {}).get("cases",[])]
    if not manifest or not manifest.get("candidate") or not manifest.get("machine"):
        failures.append("manifest: missing identity")
        manifest=manifest or {}
    if len(selection)!=len(set(selection)) or set(selection)!=set(required):
        failures.append("manifest: filtered or incomplete selection")
    if set(rows)!=set(required):
        failures.append(f"results: {len(set(required)-set(rows))} missing cells")
    records=[]
    for cell in required:
        row=rows.get(cell)
        if row is None:
            continue
        name=_key(cell)
        rate,_,_,count,_,_,kind=cell
        try:
            if "error" in row or row.get("passed") is not True or tuple(row.get("cell",()))!=cell:
                raise ValueError("recorded failure or error")
            if kind=="real-time" and row.get("late_periods")!=0:
                raise ValueError("late periods")
            latency=round(.004*rate)
            measured=row.get("measured")
            if (row.get("latency")!=latency or not isinstance(measured,list) or len(measured)!=count
                    or any(len(p)!=2 or any(abs(v-latency)>1 for v in p) for p in measured)):
                raise ValueError("reported or measured latency")
            if kind=="real-time":
                other=rows.get((*cell[:-1],"offline"))
                if (not other or "audio" not in row or row.get("audio")!=other.get("audio")
                        or row.get("frames_compared")!=other.get("frames_compared")):
                    raise ValueError("live and offline fingerprints differ")
            records+=timing(cell,row)
        except (ValueError,KeyError,TypeError) as error:
            failures.append(f"{name}: {error}")
    live=[r for r in records if r["kind"]=="real-time"]
    offline=[r for r in records if r["kind"]=="offline"]
    for r in live:
        if not r["passed"]:
            failures.append(f"{r['cell']}: {r['frames']}-frame {r['scope']} over actual-frame limit")
    owned=_memory(memory,manifest,failures)
    _regression(manifest,rows,owned,baseline,failures)
    return dict(qualified=not failures,failures=failures,timing=live,offline=offline,
                candidate=manifest.get("candidate"),machine=manifest.get("machine"))


def _regression(manifest,rows,owned,baseline,failures):
    if not isinstance(baseline,dict):
        failures.append("baseline: no approved baseline")
        return
    machine=manifest.get("machine")
    if baseline.get("machine")!=machine or not reviewed(baseline,machine,PROTOCOL):
        failures.append("baseline: unreviewed or for another machine or workload")
        return
    cells=baseline.get("cells") or {}
    for cell,row in rows.items():
        name=_key(cell)
        base=cells.get(name)
        if base is None:
            failures.append(f"{name}: no baseline")
            continue
        try:
            current=metrics(row)
        except (KeyError,TypeError):
            continue  # Already reported as incomplete.
        if base.get("latency")!=current["latency"]:
            failures.append(f"{name}: reported latency changed")
        for k,v in current["values"].items():
            ref=base.get("values",{}).get(k)
            if not _number(ref) or not _number(v):
                failures.append(f"{name}: no baseline for {k}")
            elif v>ref*REGRESSION[k.rsplit('/',1)[1]]:
                failures.append(f"{name}: {k} regressed {v} over {ref}")
    if owned is not None:
        ref=baseline.get("owned")
        if not _number(ref) or owned>ref*OWNED_REGRESSION:
            failures.append("memory: owned memory regressed or has no baseline")


def load(trial):
    manifest=json.loads((trial/"manifest.json").read_text())
    rows={}
    for cell in manifest.get("cases",[]):
        path=trial/_key(cell)/"result.json"
        if path.exists():
            rows[tuple(cell)]=json.loads(path.read_text())
    return manifest,rows


def _optional(path):
    return json.loads(path.read_text()) if path and path.exists() else None


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trial",type=Path)
    parser.add_argument("--memory",type=Path)
    parser.add_argument("--baseline",type=Path)
    parser.add_argument("--output",type=Path)
    args=parser.parse_args()
    manifest,rows=load(args.trial)
    report=evaluate(manifest,rows,_optional(args.memory),_optional(args.baseline))
    if args.output:
        args.output.write_text(json.dumps(report,indent=2)+"\n")
    for line in report["failures"][:50]:
        print(line)
    print("qualified" if report["qualified"] else f"not qualified: {len(report['failures'])} failures")
    sys.exit(int(not report["qualified"]))
