import unittest
from tools.host.fragments import checked_elapsed

class TimerTests(unittest.TestCase):
    def test_round_up_bounds(self):
        # 125/3 ns per tick. All calls include the extra quantization tick.
        for ticks,expected in [(0,42),(1,84),(2,125),(87,3667)]:
            self.assertEqual(checked_elapsed(500,500+ticks,125,3,expected),expected)
        for args in [(1,1,125,3,0),(2,1,125,3,1),(1,1,0,3,1),(1,1,125,0,1),
                     (500,587,125,3,3625)]:
            with self.assertRaises(ValueError):
                checked_elapsed(*args)
