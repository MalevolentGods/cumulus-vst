import struct
import unittest
from tools.host.performance import cases, score, compare


class Performance(unittest.TestCase):
    def test_coverage(self):
        rows=list(cases())
        self.assertEqual(len(set(rows)),2004)
        self.assertEqual(sum(bool(c[1]) for c in rows),1920)
        self.assertEqual(sum(c[-1]=="offline" for c in rows),1002)

    def test_pair_and_cold(self):
        cell=(96000,64,"stereo",2,3,0,"real-time")
        def timing(first=100000, second=120000, late=False):
            return b"".join(struct.pack("<5Q",t,t+a,t+a+b,t+(666666 if t==1 else 666667),t+(700000 if late and t>1 else a+b+1))
                            for t,a,b in [(1,first,second),(666667,50000,60000)])
        def read(data,mode=cell):
            return score(mode,data,2,1,1,1)
        result=read(timing())
        self.assertTrue(result["passed"])
        self.assertEqual(result["parts"][0]["pair"]["p99_ns"],110001)
        self.assertEqual(result["parts"][0]["a"]["cold_ns"],100001)
        self.assertFalse(read(timing(240000))["passed"])
        self.assertFalse(read(timing(late=True))["passed"])
        for data in [b"",timing()[:-1],timing(-1)]:
            with self.assertRaises(ValueError):
                read(data)
        offline=read(timing(300000),(*cell[:-1],"offline"))
        self.assertTrue(offline["passed"])
        self.assertGreater(offline["parts"][0]["pair"]["seconds_per_audio_second"],0)
        self.assertNotIn("p99_ns",offline["parts"][0]["pair"])

    def test_fragments(self):
        cell=(96000,0,"stereo",1,3,1,"real-time")
        raw=b"".join(struct.pack("<5Q",t,t+v,t+v,d,d-1) for t,v,d in
                     [(1,2000,666667),(3000,8000,666667),(666667,4000,1333334),(671000,8000,1333334)])
        result=score(cell,raw,2,1,1,1)
        self.assertEqual([p["frames"] for p in result["parts"]],[1,63])
        self.assertFalse(result["passed"])
        self.assertTrue(result["parts"][1]["a"]["passed"])

    def split_trace(self,first,second):
        # 96 kHz, nominal period 666,666 ticks at 1 ns. Rows alternate 1-frame and 63-frame calls.
        rows=[]
        for i,(a,b) in enumerate(zip(first,second)):
            t=1000+i*64*10**9//96000
            due=1000+(i+1)*64*10**9//96000
            t2=t+a+10
            rows+=[struct.pack("<5Q",t,t+a,t+a,due,t2+b+1),struct.pack("<5Q",t2,t2+b,t2+b,due,t2+b+1)]
        return b"".join(rows)

    def test_split_peak_judged_per_period(self):
        # Amended plan: p99 per actual frame count, peak against the whole 64-frame period.
        cell=(96000,0,"stereo",1,3,1,"real-time")
        n=200
        first=[400]*n; first[150]=7700   # Over 35% of a one-frame deadline (3,646 ns).
        second=[60000]*n
        result=score(cell,self.split_trace(first,second),n,0,1,1)
        self.assertTrue(result["passed"],result)
        self.assertTrue(result["parts"][0]["a"]["passed"])
        period=result["period"]["a"]
        self.assertEqual((period["frames"],period["max_ns"],period["peak_period"]),(64,7701+60001,150))
        self.assertEqual(period["misses"],0)
        second[150]=230000                  # Combined 237,702 ns > 35% of 666,667 ns.
        result=score(cell,self.split_trace(first,second),n,0,1,1)
        self.assertFalse(result["passed"])
        self.assertFalse(result["period"]["a"]["passed"])
        self.assertTrue(result["parts"][1]["a"]["passed"])
        first=[2100]*n                      # One-frame p99 over 20% of its own deadline.
        result=score(cell,self.split_trace(first,[60000]*n),n,0,1,1)
        self.assertFalse(result["passed"])
        self.assertFalse(result["parts"][0]["a"]["passed"])
        self.assertTrue(result["period"]["a"]["passed"])
        offline=score((*cell[:-1],"offline"),self.split_trace([400]*n,[60000]*n),n,0,1,1)
        self.assertNotIn("period",offline)

    def test_compare(self):
        a=dict(audio="1",frames_compared=1234,latency=192)
        self.assertTrue(compare(a,a))
        for k in a:
            self.assertFalse(compare(a,dict(a,**{k:0})))

    def test_late_period_attribution(self):
        from tools.host.performance import late_causes
        calls=[(1,2,3,10,4),(15,16,17,14,18),(20,21,25,24,26),(30,31,32,33,34)]
        raw=b"".join(struct.pack("<5Q",*row) for row in calls)
        self.assertEqual(late_causes(raw,1),dict(before_entry=1,inside_span=1,after_exit=1))

    def test_first_deadline_after_host_startup(self):
        cell=(48000,64,"stereo",1,0,0,"real-time")
        # The first cold call already missed its scheduled deadline.
        raw=struct.pack("<5Q",50033000,50033030,50033030,50032000,50033050)
        result=score(cell,raw,1,0,125,3)
        self.assertEqual(result["late_periods"],1)
        self.assertFalse(result["passed"])
