import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import wave

from tests.fixtures.generate import generate, FIXTURES


class FixtureTests(unittest.TestCase):
    def test_source_and_material(self):
        meta = json.loads((FIXTURES/"provenance.json").read_text())
        self.assertEqual(meta["sha256"], hashlib.sha256((FIXTURES/"phrase.wav").read_bytes()).hexdigest())
        self.assertGreaterEqual(len(meta["syllables"]), 8)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            manifest = generate(root)
            for kind in ("H", "T", "P"):
                for layout in ("stereo", "dual-mono"):
                    name = f"{kind}-{layout}.wav"
                    with wave.open(str(root/name)) as f:
                        self.assertEqual((f.getframerate(), f.getnchannels()), (32000,2))
                        self.assertGreaterEqual(f.getnframes(), 8*32000)
                        audio = memoryview(f.readframes(f.getnframes())).cast("h")
                        self.assertEqual(audio[::2]==audio[1::2], layout=="dual-mono")
                        self.assertTrue(4100 < max(audio) <= 4126)
                    self.assertEqual(manifest["files"][name], hashlib.sha256((root/name).read_bytes()).hexdigest())
            self.assertEqual(len(manifest["seeds"]), 3)
            self.assertGreater(manifest["prefill"], 7.42*32000)
            self.assertGreaterEqual(manifest["tail"], 60*32000)
            self.assertEqual(len(set(tuple(x) for x in manifest["mode_pairs"])), 16)
            automation = json.loads((root/"A.json").read_text())
            self.assertEqual(automation["rate"], 32000)
            for trace in manifest["seeds"]:
                self.assertEqual(trace["initial_module_seed"], 1)
                self.assertTrue(all(0 <= t < trace["module_preroll_frames"]
                                    for t, _, _ in trace["events"]))
            self.assertEqual(manifest["windows"]["tail"], [512000, 2432000])
            self.assertEqual(manifest["windows"]["active"], [256000, 512000])
            from tools.validate import DRIVERS
            self.assertIn("fixtures", DRIVERS)
