import unittest
from tools.host.openstudio import compare_lanes
from tools.study import Pilot

class HistoryTests(unittest.TestCase):
    def test_points(self):
        lanes=[dict(param="plugin_track_0_"+str(i),mode="read",readEnabled=True,
                    points=[dict(time=j,value=v) for j,v in enumerate((.4,.2,.6,.3))]) for i in (0,2)]
        compare_lanes(lanes,lanes[::-1])
        for k in ("time","value"):
            import copy
            after=copy.deepcopy(lanes)
            after[1]["points"][2][k]+=.000001
            with self.assertRaises(ValueError):
                compare_lanes(lanes,after)
        with self.assertRaises(ValueError):
            compare_lanes([],[])
    def test_pilot(self):
        pilot=Pilot()
        with self.assertRaises(ValueError):
            pilot.event(1,"mark")
        pilot.event(20,"first-view")
        pilot.event(140001,"live")
        pilot.event(300020,"recover")
        pilot.response(3,"example")
        self.assertEqual(pilot.record["events"][-1]["ms"],300000)
        self.assertFalse(pilot.record["counted"])
        self.assertNotIn("name",pilot.record)
