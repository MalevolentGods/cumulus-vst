import math
import unittest
from tools import compare as c

RATE = 32000


def tone(hz):
    return [.1*math.sin(2*math.pi*hz*i/RATE) for i in range(RATE)]


class Comparison(unittest.TestCase):
    def test_gain_and_pitch(self):
        x = tone(220)
        self.assertTrue(c.level_ok(x, x))
        self.assertFalse(c.level_ok(x, [1.2*v for v in x]))
        self.assertTrue(c.pitch_ok(x, tone(221), RATE))
        self.assertFalse(c.pitch_ok(x, tone(224), RATE))

    def test_events(self):
        self.assertTrue(c.events_ok([100], [260], RATE))
        self.assertFalse(c.events_ok([100], [261], RATE))
        self.assertFalse(c.events_ok([100, 300], [100], RATE))

    def test_decay(self):
        def damp(t):
            return [.1*10**(-2*i/RATE/t) for i in range(RATE)]
        self.assertTrue(c.decay_ok(damp(.5), damp(.51), RATE))
        self.assertFalse(c.decay_ok(damp(.5), damp(.7), RATE))
        self.assertFalse(c.decay_ok(damp(.5), [.1]*RATE, RATE))

    def test_random(self):
        base = [(10, 1, 1)]*3
        self.assertTrue(c.random_ok(base, base))
        self.assertFalse(c.random_ok(base, [(12, 1, 1)]*3))
        self.assertFalse(c.random_ok(base, [(10, 1, 2)]*3))
        self.assertFalse(c.random_ok(base, base[:2]))

    def test_silence_and_transitions(self):
        zero = [0.]*RATE
        self.assertTrue(c.silent(zero))
        self.assertFalse(c.silent([.0001]*RATE))
        self.assertFalse(c.silent([1e-8]*RATE, reset=True))
        self.assertTrue(c.transition_ok(zero, zero, RATE))
        for bad in ([.06]+zero[1:], [float("nan")]+zero[1:],
                    [i/RATE*.01 for i in range(RATE)]):
            self.assertFalse(c.transition_ok(zero, bad, RATE))

    def test_alignment_and_transients(self):
        x = [0.]*3200
        x[320] = .1
        for rate in (44100,48000,96000):
            y = c.resample(x, RATE, rate)
            self.assertEqual(len(y),rate//10)
            self.assertEqual(y.index(max(y)),rate//100)
            self.assertEqual(c.align([0.]*round(.004*rate)+y,len(y),rate), y)
        self.assertTrue(c.hits_ok(x,x,[(0,1200)],RATE))
        self.assertFalse(c.hits_ok(x,[0.]*3200,[(0,1200)],RATE))
        self.assertFalse(c.events_ok([],[],RATE))
        self.assertFalse(c.level_ok([],[]))
        self.assertFalse(c.transition_ok([.1]*640,[.1]*320+[.12]*320,RATE))
        self.assertFalse(c.transition_ok([0.]*640,[.001]*640,RATE))
        self.assertTrue(c.duration_ok(100,110))
        self.assertFalse(c.duration_ok(100,111))

    def test_listening(self):
        import tempfile, wave
        from pathlib import Path
        from array import array
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            c.excerpts(root, tone(220), [v*.5 for v in tone(220)], RATE, [(0,RATE)])
            def read(name):
                with wave.open(str(root/(name+".wav"))) as stream:
                    return array("h",stream.readframes(RATE))
            self.assertLess(abs(c.db(c.rms(read("A"))/c.rms(read("B")))),.1)
            self.assertFalse(c.level_ok(read("reference"),read("candidate")))
