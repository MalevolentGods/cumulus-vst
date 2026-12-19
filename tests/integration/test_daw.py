import copy
import unittest
from tools.host.journey import compare_project, recorded

class ProjectTests(unittest.TestCase):
    def setUp(self):
        self.lanes=[dict(param="plugin_track_0_"+str(i),points=[
            dict(time=.1,value=0),dict(time=.2,value=1),dict(time=.4,value=0)])
            for i in range(12)]
        self.tracks=[dict(id=i,active=i,point=10+i,bypass=bool(i),lanes=self.lanes if not i else [])
                     for i in (0,1)]

    def test_real_capture(self):
        recorded(self.lanes)
        for i in range(12):
            with self.assertRaises(ValueError):
                recorded(self.lanes[:i]+self.lanes[i+1:])
        for i in (0,1,10):
            bad=copy.deepcopy(self.lanes)
            bad[i]["points"].pop(1)
            with self.assertRaises(ValueError):
                recorded(bad)

    def test_reopen(self):
        compare_project(self.tracks,self.tracks[::-1])
        for key in ("bypass","active","point","lanes"):
            copy2=copy.deepcopy(self.tracks)
            copy2[0][key]=copy2[1][key]
            with self.assertRaises(ValueError):
                compare_project(self.tracks,copy2)

    def test_native_queue(self):
        from tools.host.journey import delivered
        points=[(round(44100*p["time"]),100+i,p["value"])
                for i,lane in enumerate(self.lanes) for p in lane["points"]]
        delivered(self.lanes,points)
        for index in (0,1,9,10,11):
            bad=points.copy()
            bad.pop(3*index+1)
            with self.assertRaises(ValueError):
                delivered(self.lanes,bad)
        with self.assertRaises(ValueError):
            delivered(self.lanes,points+[(100,119,0)])
        with self.assertRaises(ValueError):
            delivered(self.lanes,[(t+256,p,v) for t,p,v in points])

    def test_subsample_diagonal(self):
        from tools.host.journey import delivered
        # Both coordinates have another knot just after the playable frame.
        # At frame 8820 the linear ramp from 1 to 0 is halfway through.
        for lane in self.lanes[:2]:
            lane["points"][1]["time"] = 8819.75/44100
            lane["points"].insert(2,dict(time=8820.25/44100,value=0))
        points=[(round(44100*p["time"]),100+i,p["value"])
                for i,lane in enumerate(self.lanes) if i>=2 for p in lane["points"]]
        for pid in (100,101):
            points.extend([(0,pid,0),(8820,pid,.5),(8821,pid,0)])
        delivered(self.lanes,points)
        for wrong in (0.,1.,.49):
            with self.assertRaises(ValueError):
                delivered(self.lanes,[(t,p,wrong if t==8820 and p==100 else v) for t,p,v in points])

    def test_export(self):
        from tools.host.journey import compare_export_audio
        import math
        samples=[.1*math.sin(i/50) for i in range(44100*2)]
        compare_export_audio(samples,samples,False)
        for bad,normalize in [(samples,True),(samples[2:],False),([0]*len(samples),False),
                              ([v*2 for v in samples],False),([math.nan]+samples[1:],False)]:
            with self.assertRaises(ValueError):
                compare_export_audio(samples,bad,normalize)
