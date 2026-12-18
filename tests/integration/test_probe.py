import unittest
from tools.host.openstudio import check_probe


class NativeProbe(unittest.TestCase):
    def test_requires_actual_journey(self):
        observations = dict(candidate="hash", device_rate=48000, block=128,
                            stereo=True, insertion=True, delivered_queues=True,
                            echo=True, bypass=True, suspension_observed=True,
                            saved=True, reopened=True, export=True, restored_settings=True)
        check_probe(observations, "hash")
        for key in observations:
            with self.subTest(key=key), self.assertRaises(ValueError):
                check_probe({k:v for k,v in observations.items() if k != key}, "hash")
        with self.assertRaises(ValueError):
            check_probe(observations, "wrong")

    def test_native_trace(self):
        from tools.host.openstudio import trace_summary
        rows = ['Q 0 0 100 0 0', 'Q 1 1 112 0 1', 'P 0 1 256 1', 'P 1 5806 256 1',
                'P 2 11611 256 1', 'P 3 17416 256 1','E 1']
        result = trace_summary(rows)
        self.assertEqual(result["frames"],1024)
        self.assertTrue(result["echo"])
        self.assertTrue(result["delivered_queues"])
        self.assertFalse(trace_summary(rows[:1]+rows[2:])["delivered_queues"])
        with self.assertRaises(ValueError):
            trace_summary(rows+['overflow'])

    def test_live_bypass_and_suspension_are_separate(self):
        from tools.host.openstudio import live_trace
        rows = ["CMLS_BEGIN","E 1","Q 0 0 100 0 0.625","Q 0 1 112 0 1",
                "Q 50 2 112 0 0"]
        rows += [f"P {i} {5805*i+(700000 if i>=100 else 0)} 256 {int(i<50)}"
                 for i in range(150)] + ["CMLS_END"]
        self.assertTrue(live_trace(rows)["suspension_observed"])
        for old,new in (("E 1","E 0"),("256 1","256 0"),("0.625","0.5"),
                        ("Q 50 2 112 0 0",""),("CMLS_END",""),("256","512")):
            with self.subTest(old=old), self.assertRaises(ValueError):
                live_trace([line.replace(old,new) for line in rows])
        with self.assertRaises(ValueError):
            live_trace(rows[:105]+["CMLS_END"])

    def test_journey_rejects_dry_output_and_missing_edges(self):
        from tools.host.openstudio import compare_audio, journey_trace
        import array
        expected=array.array("f",[.1,-.1]*44100)
        self.assertEqual(compare_audio(expected,expected)["max_error"],0)
        for wrong in (expected[:-2], [0.]*len(expected), [float("nan")]*len(expected)):
            with self.assertRaises(ValueError):
                compare_audio(wrong,expected)
        with self.assertRaises(ValueError):
            journey_trace(["CMLS_BEGIN","E 1","P 0 1 256 1","CMLS_END"])

class DesignatedHost(unittest.TestCase):
    def test_release_pin(self):
        from tools.host.openstudio import DAW, HOST_HASH, verify_host, bundle_digest
        from tempfile import TemporaryDirectory
        from pathlib import Path
        from unittest.mock import patch
        import hashlib
        self.assertEqual(HOST_HASH, "7ca41ac48052f714eeaa4c2462b36d90ee7f191dec026c8dc5f1143e71957d1d")
        self.assertIn(HOST_HASH, DAW.parts)
        with TemporaryDirectory() as folder:
            app=Path(folder)/"OpenStudio.app"
            exe=app/"Contents/MacOS/OpenStudio"
            exe.parent.mkdir(parents=True)
            exe.write_bytes(b"release")
            asset=app/"index.html"
            asset.write_text("original")
            with patch.multiple("tools.host.openstudio",DAW=exe,
                                HOST_HASH=hashlib.sha256(b"release").hexdigest(),
                                BUNDLE_HASH=bundle_digest(app)):
                verify_host()
                asset.write_text("modified")
                with self.assertRaises(ValueError):
                    verify_host()
                asset.write_text("original")
                exe.write_bytes(b"other")
                with self.assertRaises(ValueError):
                    verify_host()
