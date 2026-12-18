import sys
import tempfile
import unittest
from pathlib import Path

from tools.validate import select, complete, run, discover
from tools.evidence import digest


class RunnerTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_missing_fixture(self):
        with self.assertRaises(FileNotFoundError):
            digest(self.root / "phrase.wav")

    def test_partial_stale_and_filtered(self):
        required = select("fast")
        rows = {case: dict(status="pass", identity="abc") for case in required}
        self.assertTrue(complete(required, rows, "abc", False))
        self.assertFalse(complete(required, rows, "abc", True))
        self.assertFalse(complete(required, rows, "xyz", False))
        for name in ("validator", "fixtures", "render:42"):
            subset = rows.copy()
            del subset[name]
            self.assertFalse(complete(required, subset, "abc", False))
        rows["validator"]["status"] = "skipped"
        self.assertFalse(complete(required, rows, "abc", False))

    def test_selection(self):
        self.assertEqual(select("full", "G3", 42), ["G3:42"])
        self.assertTrue(set(select("host") + select("fast")) <= set(select("full")))
        with self.assertRaises(ValueError):
            select("fast", "G3")
        with self.assertRaises(ValueError):
            select("full", "G3", 2**32)

    def test_timeout(self):
        with self.assertRaises(TimeoutError):
            run([sys.executable, "-c", "import time; time.sleep(10)"],
                self.root / "log", timeout=.1)

    def test_missing_module(self):
        (self.root / "Cumulus.vst3").mkdir()
        with self.assertRaises(FileNotFoundError):
            discover(self.root)

    def test_artifacts_and_seed(self):
        from tools.validate import external
        from tools.evidence import save
        helper = self.root/"helper.py"
        helper.write_text("""
import json, pathlib, sys
out = pathlib.Path(sys.argv[1])
assert sys.argv[2:] == ['G3', '42']
for name in ['input.wav', 'actual.wav', 'expected.wav', 'trace.json']:
    (out/name).write_bytes(b'test')
(out/'case.json').write_text(json.dumps(dict(status='fail', measurements=[
    dict(value=2, unit='ms')], limits={'delay': 1})))
""")
        row = dict(rerun="test")
        report = dict(profile="full", status="fail", results={"G3:42": row})
        self.assertEqual(external([sys.executable, helper], "G3:42", self.root, row), "fail")
        save(self.root, report)
        self.assertEqual(row["measurements"][0]["unit"], "ms")
        for name in ["actual.wav", "expected.wav", "input.wav", "trace.json"]:
            self.assertIn("G3-42/"+name, report["artifacts"])
