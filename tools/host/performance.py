"""Mac Release module matrix. A trial always produces a new evidence directory."""
import argparse
from array import array
import csv
from concurrent.futures import ThreadPoolExecutor
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import time
import wave

ROOT=Path(__file__).resolve().parents[2]
if not __package__:
    sys.path.insert(0,str(ROOT))
from tools.matrix import cells, RATES, SPLITS, MODES

HOST=ROOT/"build/benchmark_host"
BUNDLE=ROOT/"build/scan/Cumulus.vst3"
BINARY=BUNDLE/"Contents/MacOS/Cumulus"
ROW=struct.Struct("<5Q")


def cases():
    # A zero nominal size denotes a split 64-frame period. Each run scores both sides.
    yield from cells()
    for hz,n,split,kind in itertools.product(RATES,(1,2),SPLITS,MODES):
        yield (hz,0,"stereo",n,3,split,kind)


def compare(a,b):
    return all(a[k]==b[k] for k in ("audio","frames_compared","latency"))


def score(cell,raw,periods,warm,num,den):
    rate,block,layout,count,mode,variant,kind=cell
    sizes=[block] if block else [variant,64-variant]
    live=kind=="real-time"
    if (len(raw)!=ROW.size*len(sizes)*periods or min(num,den)<=0
            or not 0<=warm<periods):
        raise ValueError("Incomplete capture")
    parts=[dict(frames=n) for n in sizes]
    names=("a","b","pair") if count==2 else ("a",)
    durations=[{name:[] for name in names} for _ in sizes]
    late=last=0
    origin=None
    for i,(start,mid,end,deadline,finish) in enumerate(ROW.iter_unpack(raw)):
        if not (0<start<=mid<=end and last<=start and (count==2 or mid==end)):
            raise ValueError(f"Invalid timestamps at call {i}")
        side=i%len(sizes)
        if side==0:
            if live:
                period=i//len(sizes)
                scale=(block or 64)*10**9*den
                if origin is None:
                    origin=deadline-scale//(rate*num)
                if (origin<=0 or deadline!=origin+(period+1)*scale//(rate*num)
                        or start<origin+period*scale//(rate*num)):
                    raise ValueError("Incorrect pacing or deadline")
            due,done=deadline,finish
            late+=int(live and finish>deadline)
        if due!=deadline or done!=finish or finish<end:
            raise ValueError("Invalid period")
        last=finish if side==len(sizes)-1 else end
        for name,ticks in zip(names,(mid-start,end-mid,end-start)):
            durations[side][name].append(((ticks+1)*num+den-1)//den)
    passed=not late
    split=len(sizes)>1
    def timed(ns,n,factor,peak_scored=True):
        peak=max(ns)
        p99=sorted(ns[warm:])[math.ceil((periods-warm)*.99)-1]
        limit=n*10**9
        row=dict(calls=len(ns),cold_ns=ns[0],max_ns=peak,peak_period=ns.index(peak),
                 p99_ns=p99,deadline_ns=limit/rate,p99_fraction=p99*rate/limit,max_fraction=peak*rate/limit)
        ok=p99*rate*100<=20*factor*limit
        if peak_scored:
            misses=sum(v*rate>limit for v in ns)
            ok=ok and not misses and peak*rate*100<=35*factor*limit
            row["misses"]=misses
        row["passed"]=ok
        return row
    for part,group in zip(parts,durations):
        n=part["frames"]
        for name,ns in group.items():
            if live:
                # Amended plan: a short split part is held to its own p99 limit. Its peak
                # and misses are judged with the other part against the 64-frame period.
                part[name]=row=timed(ns,n,2 if name=="pair" else 1,not split)
                passed &= row["passed"]
            else:
                peak=max(ns)
                part[name]=dict(calls=len(ns),cold_ns=ns[0],max_ns=peak,peak_period=ns.index(peak),
                                seconds_per_audio_second=sum(ns)*rate/(len(ns)*n*1e9))
    result=dict(parts=parts,passed=passed,late_periods=late if live else None)
    if live and split:
        result["period"]={}
        for name in names:
            combined=[sum(side) for side in zip(*(group[name] for group in durations))]
            row=result["period"][name]=dict(frames=64,**timed(combined,64,2 if name=="pair" else 1))
            result["passed"] &= row["passed"]
    return result


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def key(cell):
    return "-".join(map(str,cell))


def material(output):
    fixtures=ROOT/"artifacts/fixtures"
    files=json.loads((fixtures/"manifest.json").read_text())["files"]
    hashes={}
    for layout in ("stereo","dual-mono"):
        dest=output/(layout+".f32")
        with dest.open("wb") as stream:
            for name in "PHT":
                src=fixtures/f"{name}-{layout}.wav"
                if digest(src)!=files[src.name]:
                    raise ValueError("Changed matrix fixture")
                with wave.open(str(src)) as wav:
                    if wav.getparams()[:4]!=(2,2,32000,256000):
                        raise ValueError("Unexpected fixture format")
                    pcm=array("h",wav.readframes(256000))
                    if layout=="dual-mono" and pcm[::2]!=pcm[1::2]:
                        raise ValueError("Dual-mono channels differ")
                    array("f",(v/32768 for v in pcm)).tofile(stream)
        hashes[dest.name]=digest(dest)
    return hashes


def durations(identity):
    warm,measure=identity.get("seconds",(10,60))
    return warm,measure,min(26,warm+measure)


def periods_for(cell,identity):
    hz,block,*_,kind=cell
    warm_s,measure_s,window=durations(identity)
    size=block or 64
    if kind!="real-time":
        return 0,math.ceil(window*hz/size),window
    warm=math.ceil(warm_s*hz/size)
    return warm,warm+math.ceil(measure_s*hz/size),window


def collect(cell,d,identity):
    hz,block,layout,count,mode,variant,kind=cell
    d.mkdir()
    warm,periods,window=periods_for(cell,identity)
    result=dict(cell=cell,passed=False)
    try:
        env=dict(os.environ,CUMULUS_MATRIX_SECONDS="%d,%d"%tuple(identity.get("seconds",(10,60))))
        with (d/"host.log").open("w") as log:
            subprocess.run([HOST,BUNDLE,"matrix",*map(str,cell),d],stdout=log,stderr=subprocess.STDOUT,
                           check=True,timeout=110,env=env)
        info=json.loads((d/"capture.json").read_text())
        if (info["periods"]!=periods or info["frames_compared"]!=window*hz
                or info["latency"]!=round(.004*hz) or info["cell"]!=list(cell)
                or len(info["measured"])!=count or any(len(pair)!=2 or
                   any(abs(x-info["latency"])>1 for x in pair) for pair in info["measured"])
                or digest(BINARY)!=identity["candidate"] or digest(HOST)!=identity["host"]):
            raise ValueError("Cell configuration or executable changed")
        raw=(d/"ticks.bin").read_bytes()
        result.update(info,warmup_periods=warm,ticks_sha256=hashlib.sha256(raw).hexdigest())
        result.update(score(cell,raw,periods,warm,*info["tick_ns"]))
    except (OSError,ValueError,KeyError,subprocess.SubprocessError) as error:
        result.update(error=str(error),passed=False)
    (d/"result.json").write_text(json.dumps(result,indent=2)+"\n")
    return result


def run(output,selection,workers,seconds=(10,60)):
    output.mkdir(parents=True)
    cache=(ROOT/"build/CMakeCache.txt").read_text().splitlines()
    if not all(k in cache for k in ("CMAKE_BUILD_TYPE:STRING=Release","CUMULUS_EVENT_PROFILE:BOOL=OFF",
            "CUMULUS_NATIVE_TRACE:BOOL=OFF","CUMULUS_SANITIZER:STRING=")):
        raise ValueError("Expected uninstrumented Release")
    identity=dict(candidate=digest(BINARY),host=digest(HOST),workers=workers,
                  machine=subprocess.check_output(["uname","-msr"],text=True).strip(),
                  cases=selection,seconds=list(seconds),started=time.time(),sources=material(output))
    (output/"manifest.json").write_text(json.dumps(identity,indent=2))
    def trial(cell):
        return collect(cell,output/key(cell),identity)
    i=0
    for kind,nominal in itertools.product(MODES,(True,False)):
        group=[c for c in selection if c[-1]==kind and bool(c[1])==nominal]
        # No offline throughput work can overlap a paced cell. Limit
        # concurrency for the short splits with microsecond deadlines.
        limit=workers if nominal and kind=="real-time" else 4 if kind=="offline" else min(workers,4)
        with ThreadPoolExecutor(max_workers=limit) as pool:
            for r in pool.map(trial,group):
                i+=1
                print(i,len(selection),key(r["cell"]),r["passed"],r.get("error",""),flush=True)
    return audit(output)


def late_causes(raw,sides):
    """Locate the deadline relative to the public calls in each late period."""
    counts=dict(before_entry=0,inside_span=0,after_exit=0)
    calls=iter(ROW.iter_unpack(raw))
    for start,_,end,due,finish in calls:
        if sides==2:
            end=next(calls)[2]
        if finish>due:
            counts["before_entry" if start>due else
                   "inside_span" if end>due else "after_exit"]+=1
    return counts


def replay(output,cell,row,identity):
    d=output/key(cell)
    info=json.loads((d/"capture.json").read_text())
    if any(row[k]!=value for k,value in info.items()):
        raise ValueError(f"Changed capture: {cell}")
    hz,block,_,count,_,_,kind=cell
    live=kind=="real-time"
    warm,periods,_=periods_for(cell,identity)
    if (info["periods"]!=periods or row["warmup_periods"]!=warm
            or info["latency"]!=round(hz*.004) or len(info["measured"])!=count
            or any(len(pair)!=2 or any(abs(v-info["latency"])>1 for v in pair)
                   for pair in info["measured"])):
        raise ValueError(f"Wrong period count or latency: {cell}")
    raw=(d/"ticks.bin").read_bytes()
    result=score(cell,raw,periods,warm,*info["tick_ns"])
    if any(row[k]!=v for k,v in result.items()):
        raise ValueError(f"Timing does not match trace: {cell}")
    causes=late_causes(raw,1 if block else 2) if live else {}
    for side,part in enumerate(row["parts"]):
        for scope,metrics in part.items():
            if scope!="frames":
                yield dict(cell=key(cell),rate=hz,frames=part["frames"],side=side,
                           scope=scope,kind=kind,passed_cell=row["passed"],
                           **causes,**metrics)
    for scope,metrics in row.get("period",{}).items():
        yield dict(cell=key(cell),rate=hz,side="period",scope=scope,kind=kind,
                   passed_cell=row["passed"],**causes,**metrics)


def audit(output,verify=False):
    manifest=json.loads((output/"manifest.json").read_text())
    if any(digest(output/name)!=h for name,h in manifest["sources"].items()):
        raise ValueError("Changed matrix input")
    rows={}
    failures=[]
    mismatches=[]
    for cell in map(tuple,manifest["cases"]):
        d=output/key(cell)
        row=json.loads((d/"result.json").read_text())
        if tuple(row["cell"])!=cell or cell in rows:
            raise ValueError("Wrong or duplicate cell")
        rows[cell]=row
        if not row["passed"]:
            failures.append(cell)
        if "audio" in row and digest(d/"ticks.bin")!=row["ticks_sha256"]:
            raise ValueError("Changed ticks")
    comparisons=0
    for cell,row in rows.items():
        other=rows.get((*cell[:-1],"offline"))
        if cell[-1]=="real-time" and other:
            comparisons+=1
            if "audio" not in row or "audio" not in other or not compare(row,other):
                mismatches.append(cell)
    if verify:
        records=[entry for cell,row in rows.items() if "audio" in row
                 for entry in replay(output,cell,row,manifest)]
        with (output/"measurements.csv").open("w",newline="") as stream:
            fields=list(dict.fromkeys(k for r in records for k in r))
            writer=csv.DictWriter(stream,fieldnames=fields)
            writer.writeheader()
            writer.writerows(records)
    summary=dict(total=len(rows),complete=set(rows)==set(cases()),failed=failures,
                 comparisons=comparisons,mismatches=mismatches)
    if verify:
        if json.loads((output/"summary.json").read_text())!=json.loads(json.dumps(summary)):
            raise ValueError("Changed summary")
    else:
        (output/"summary.json").write_text(json.dumps(summary,indent=2))
    print("cells",len(rows),"failed",len(failures),"comparisons",comparisons,"mismatches",len(mismatches))
    return not failures and not mismatches


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("output",type=Path)
    parser.add_argument("--workers",type=int,default=1)
    parser.add_argument("--kind",choices=MODES)
    parser.add_argument("--group",choices=["nominal","splits"])
    parser.add_argument("--retry",type=Path)
    parser.add_argument("--audit",action="store_true")
    parser.add_argument("--seconds",default="10,60",
                        help="warm-up,measured seconds per real-time cell (owner's short profile: 2,10)")
    args=parser.parse_args()
    if args.audit:
        sys.exit(int(not audit(args.output,verify=True)))
    cells_to_run=list(cases())
    if args.retry:
        summary=json.loads((args.retry/"summary.json").read_text())
        cells_to_run=[c for c in cells_to_run if list(c) in summary["failed"] or
                      any(tuple(m[:-1])==c[:-1] for m in summary["mismatches"])]
    if args.kind:
        cells_to_run=[c for c in cells_to_run if c[-1]==args.kind]
    if args.group:
        cells_to_run=[c for c in cells_to_run if bool(c[1])==(args.group=="nominal")]
    if not cells_to_run:
        parser.error("Empty selection")
    # Separate timing from unpaced throughput, with the most demanding rate first.
    cells_to_run.sort(key=lambda c:(c[-1]=="offline",not c[1],-c[0],c[1],-c[4]))
    seconds=tuple(int(v) for v in args.seconds.split(","))
    if len(seconds)!=2 or min(seconds)<1:
        parser.error("Expected --seconds warm,measure")
    sys.exit(int(not run(args.output.resolve(),cells_to_run,args.workers,seconds)))
