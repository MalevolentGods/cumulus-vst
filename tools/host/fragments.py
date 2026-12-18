"""Summarize the two callbacks in each paced 64-frame period independently."""
from argparse import ArgumentParser
import csv
import hashlib
import json
import math
from pathlib import Path
import re


def checked_elapsed(start,end,num,den,reported):
    if start<=0 or end<start or min(num,den)<=0:
        raise ValueError("Invalid clock observations")
    upper=((end-start+1)*num+den-1)//den
    if reported!=upper:
        raise ValueError("Incorrect upper bound for measured ticks")
    return upper


def summarize(prefix,rate,split,count,binary):
    periods=math.ceil(70*rate/64)
    text=prefix.with_suffix(".log").read_text().strip()
    match=re.fullmatch(r"periods (\d+) late (\d+) max_wake_ns (\d+)(?: tick_ns (\d+)/(\d+))?",text)
    if not match or int(match[1])!=periods:
        raise ValueError("Incomplete pacing log")
    late=int(match[2])
    data=[[],[]]
    tick=tuple(map(int,match.groups()[3:])) if match[4] else None
    last=0
    same=[0,0]
    raw=prefix.with_suffix(".csv")
    with raw.open() as f:
        for i,row in enumerate(csv.DictReader(f)):
            side=i%2
            if (i!=int(row["call"]) or int(row["frames"])!=(64-split if side else split)
                    or int(row["ns"])<=0 or int(row["freeze_event"])!=(i%1501==813)
                    or int(row["position_event"])!=(i%501==0)):
                raise ValueError(f"Incomplete trace near call {i}")
            ns=int(row["ns"])
            if tick:
                start,end=int(row["start_tick"]),int(row["end_tick"])
                if start<last:
                    raise ValueError("Overlapping timing samples")
                ns=checked_elapsed(start,end,*tick,ns)
                same[side]+=start==end
                last=end
            data[side].append(ns)
    result=dict(rate=rate,split=split,instances=count,processor="Spectral",quality=0,
                warmup_seconds=10,measured_seconds=60,periods=periods,late_periods=late,
                max_wake_ns=int(match[3]),source_sha256=hashlib.sha256(raw.read_bytes()).hexdigest(),
                binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),parts=[])
    if tick:
        result.update(tick_ns=tick,same_tick_calls=same,rounding="ceil((elapsed_ticks + 1) * tick_ns)")
    for side,values in enumerate(data):
        if len(values)!=periods:
            raise ValueError("Partial timing data")
        n=(64-split if side else split)
        deadline=1e9*n/rate
        steady=values[math.ceil(10*rate/64):]
        peak=max(values)
        peak_index=values.index(peak)*2+side
        p99=sorted(steady)[math.ceil(len(steady)*.99)-1]
        misses=sum(t>deadline for t in values)
        result["parts"].append(dict(side=side,frames=n,calls=len(values),cold_ns=values[0],
            deadline_ns=deadline,p99_ns=p99,p99_limit_ns=.20*count*deadline,p99_fraction=p99/deadline,
            max_ns=peak,max_fraction=peak/deadline,max_limit_ns=.35*count*deadline,
            peak_call=peak_index,peak_freeze=peak_index%1501==813,peak_move=peak_index%501==0,
            misses=misses,measured_misses=sum(t>deadline for t in steady),steady_max_ns=max(steady),
            passed=not misses and p99<=.2*count*deadline and peak<=.35*count*deadline))
    result["passed"]=not late and all(p["passed"] for p in result["parts"])
    return result


if __name__=="__main__":
    parser=ArgumentParser()
    parser.add_argument("prefix",type=Path)
    parser.add_argument("binary",type=Path)
    parser.add_argument("rate",type=int,choices=(44100,48000,96000))
    parser.add_argument("split",type=int,choices=(1,2,4,8,16,32,63))
    parser.add_argument("count",type=int,choices=(1,2))
    args=parser.parse_args()
    result=summarize(args.prefix,args.rate,args.split,args.count,args.binary)
    args.prefix.with_suffix(".json").write_text(json.dumps(result,indent=2)+"\n")
    raise SystemExit(int(not result["passed"]))
