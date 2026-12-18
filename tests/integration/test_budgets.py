"""T067: every absolute and regression budget fails closed on missing or mismatched evidence."""
import copy
import unittest

from tools import budgets
from tools.host.performance import cases, key

CANDIDATE="c"*64
HOST="h"*64
MACHINE="Darwin 27.2.0 arm64"


def part(frames,rate,count,live,scale=.1):
    d=frames*1e9/rate
    out=dict(frames=frames)
    for name in (("a","b","pair") if count==2 else ("a",)):
        f=2 if name=="pair" else 1
        if live:
            out[name]=dict(calls=10,cold_ns=round(.1*d),max_ns=round(.3*d*f*scale/.1),
                           p99_ns=round(.15*d*f*scale/.1),misses=0,passed=True)
        else:
            out[name]=dict(calls=10,cold_ns=1,max_ns=1,seconds_per_audio_second=.01*f)
    return out


def result(cell):
    rate,block,_,count,_,variant,kind=cell
    sizes=[block] if block else [variant,64-variant]
    live=kind=="real-time"
    out=dict(cell=list(cell),passed=True,audio="1",frames_compared=26*rate,
             latency=round(.004*rate),measured=[[round(.004*rate)]*2]*count,
             parts=[part(n,rate,count,live) for n in sizes],
             late_periods=0 if live else None)
    if live and not block:
        out["period"]={k:dict(v,frames=64) for k,v in part(64,rate,count,True).items() if k!="frames"}
    return out


def trial():
    selection=list(cases())
    manifest=dict(candidate=CANDIDATE,host=HOST,machine=MACHINE,cases=[list(c) for c in selection])
    return manifest,{c:result(c) for c in selection}


def memory():
    return dict(candidate=CANDIDATE,machine=MACHINE,instances=2,owned=[4*1024**2]*2,
                editor=8*1024**2,state=64*1024,private_growth=[1024]*2,
                leaks=0,allocs=0,frees=0)


def baseline_from(manifest,rows):
    cells={key(c):budgets.metrics(r) for c,r in rows.items()}
    return dict(machine=MACHINE,workload="v1",approved=True,reviewer="Owner",
                trials=["pass"]*3,unresolved=[],identity=MACHINE,protocol="v1",
                cells=cells,owned=4*1024**2)


class Budgets(unittest.TestCase):
    def setUp(self):
        self.manifest,self.rows=trial()
        self.memory=memory()
        self.baseline=baseline_from(self.manifest,self.rows)

    def evaluate(self,**kw):
        args=dict(manifest=self.manifest,rows=self.rows,memory=self.memory,baseline=self.baseline)
        args.update(kw)
        return budgets.evaluate(**args)

    def test_clean_evidence_qualifies(self):
        report=self.evaluate()
        self.assertEqual(report["failures"],[])
        self.assertTrue(report["qualified"])
        # Offline throughput stays separate from real-time timing.
        self.assertTrue(report["offline"])
        self.assertTrue(all(r["kind"]=="offline" for r in report["offline"]))
        self.assertTrue(all(r["kind"]=="real-time" for r in report["timing"]))

    def test_missing_or_filtered_evidence(self):
        cell=next(iter(self.rows))
        rows=dict(self.rows); del rows[cell]
        self.assertFalse(self.evaluate(rows=rows)["qualified"])
        manifest=dict(self.manifest,cases=self.manifest["cases"][1:])
        self.assertFalse(self.evaluate(manifest=manifest)["qualified"])
        broken=dict(self.rows); broken[cell]=dict(self.rows[cell],error="timeout",passed=False)
        self.assertFalse(self.evaluate(rows=broken)["qualified"])
        self.assertFalse(self.evaluate(memory=None)["qualified"])
        self.assertFalse(self.evaluate(baseline=None)["qualified"])

    def test_mismatched_identity(self):
        self.assertFalse(self.evaluate(memory=dict(self.memory,candidate="d"*64))["qualified"])
        self.assertFalse(self.evaluate(memory=dict(self.memory,machine="other"))["qualified"])
        self.assertFalse(self.evaluate(baseline=dict(self.baseline,machine="other"))["qualified"])
        self.assertFalse(self.evaluate(baseline=dict(self.baseline,approved=False))["qualified"])

    def split(self,rate,size,count):
        return next(c for c in self.rows if c[0]==rate and c[1]==0 and c[3]==count
                    and c[5]==size and c[-1]=="real-time")

    def test_split_limits_per_fragment_and_period(self):
        for count,scope in ((1,"a"),(2,"b"),(2,"pair")):
            cell=self.split(96000,1,count)
            f=2 if scope=="pair" else 1
            d=1e9/96000
            # Amended plan: a one-frame peak over 35% of its own deadline is judged with the period.
            rows=copy.deepcopy(self.rows)
            rows[cell]["parts"][0][scope]["max_ns"]=round(.74*d*f)
            self.assertTrue(self.evaluate(rows=rows,baseline=baseline_from(self.manifest,rows))["qualified"])
            # The p99 limit still applies to the actual frame count.
            rows[cell]["parts"][0][scope]["p99_ns"]=round(.21*d*f)
            report=self.evaluate(rows=rows,baseline=baseline_from(self.manifest,rows))
            self.assertFalse(report["qualified"])
            self.assertTrue(any(x["frames"]==1 and x["scope"]==scope for x in report["timing"]
                                if not x["passed"]))
            # The combined period peak is limited to 35% (70% for a pair) of 64 frames.
            rows=copy.deepcopy(self.rows)
            rows[cell]["period"][scope]["max_ns"]=round(.36*64*d*f)
            report=self.evaluate(rows=rows,baseline=baseline_from(self.manifest,rows))
            self.assertFalse(report["qualified"])
            self.assertTrue(any(x["frames"]==64 and x["side"]=="period" and not x["passed"]
                                for x in report["timing"]))
            rows=copy.deepcopy(self.rows)
            rows[cell]["period"][scope]["misses"]=1
            self.assertFalse(self.evaluate(rows=rows)["qualified"])
            rows=copy.deepcopy(self.rows)
            del rows[cell]["period"]
            self.assertFalse(self.evaluate(rows=rows)["qualified"])

    def test_misses_late_periods_and_fingerprints(self):
        cell=self.split(48000,4,1)
        nominal=next(c for c in self.rows if c[1]==64 and c[-1]=="real-time")
        rows=copy.deepcopy(self.rows)
        rows[nominal]["parts"][0]["a"]["misses"]=1
        self.assertFalse(self.evaluate(rows=rows)["qualified"])
        for change in (lambda r:r["period"]["a"].update(misses=1),
                       lambda r:r.update(late_periods=1),
                       lambda r:r.update(latency=r["latency"]+1),
                       lambda r:r.update(measured=[[r["latency"],r["latency"]+2]]),
                       lambda r:r.update(audio="2")):
            rows=copy.deepcopy(self.rows)
            change(rows[cell])
            self.assertFalse(self.evaluate(rows=rows)["qualified"])

    def test_memory_limits(self):
        for k,v in dict(owned=[16*1024**2+1,1],editor=32*1024**2+1,state=512*1024+1,
                        private_growth=[1024**2+1,0],leaks=1,allocs=1,frees=1).items():
            self.assertFalse(self.evaluate(memory=dict(self.memory,**{k:v}))["qualified"],k)
        self.assertFalse(self.evaluate(memory=dict(self.memory,owned=[1]))["qualified"])

    def test_regressions(self):
        cell=self.split(96000,63,2)
        d=63e9/96000
        for scope,field,ratio in (("a","p99_ns",1.11),("pair","max_ns",1.16)):
            rows=copy.deepcopy(self.rows)
            v=rows[cell]["parts"][0][scope][field]
            rows[cell]["parts"][0][scope][field]=round(v*ratio)
            self.assertFalse(self.evaluate(rows=rows)["qualified"],(scope,field))
            rows[cell]["parts"][0][scope][field]=round(v*(ratio-.02))
            self.assertTrue(self.evaluate(rows=rows)["qualified"],(scope,field))
        off=next(c for c in self.rows if c[-1]=="offline")
        rows=copy.deepcopy(self.rows)
        rows[off]["parts"][0]["a"]["seconds_per_audio_second"]*=1.11
        self.assertFalse(self.evaluate(rows=rows)["qualified"])
        self.assertFalse(self.evaluate(memory=dict(self.memory,owned=[round(4*1024**2*1.06)]*2))["qualified"])
        base=copy.deepcopy(self.baseline)
        del base["cells"][key(off)]
        self.assertFalse(self.evaluate(baseline=base)["qualified"])
        base=copy.deepcopy(self.baseline)
        base["cells"][key(cell)]["latency"]+=1
        self.assertFalse(self.evaluate(baseline=base)["qualified"])

    def test_absolute_limits_apply_without_regression(self):
        # A matching baseline cannot excuse an absolute violation.
        cell=self.split(96000,1,1)
        rows=copy.deepcopy(self.rows)
        rows[cell]["period"]["a"]["max_ns"]=round(.5*64e9/96000)
        base=baseline_from(self.manifest,rows)
        self.assertFalse(self.evaluate(rows=rows,baseline=base)["qualified"])


if __name__=="__main__":
    unittest.main()
