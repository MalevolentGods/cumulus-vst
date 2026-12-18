import json
import os
from pathlib import Path
import subprocess
import sys
import unittest

BINARY = Path(os.environ.get("CUMULUS_SCHEDULE_PROBE", Path(__file__).resolve().parents[2]/"build/schedule_probe"))


class ScheduleProbe(unittest.TestCase):
    def test_every_split_catches_synchronized_work(self):
        data = json.loads(subprocess.check_output([BINARY, "--smoke"]))
        expected = {(r, n, f, p) for r in (44100, 48000, 96000)
                    for n in (1, 2, 4, 8, 16, 32, 63, 64)
                    for f in {n, 64-n} if f for p in (1, 2)}
        for row in data["cells"]:
            r, n, f, p = (row[k] for k in ("rate", "split", "frames", "instances"))
            expected.remove((r, n, f, p))
            self.assertGreater(row["stereo_hops"], 0)
            self.assertGreater(row["non_boundary_calls"], 0)
            self.assertGreater(row["non_boundary_max_ns"], 0)
            self.assertGreater(row["hop_max_ns"], 0)
            self.assertGreaterEqual(row["max_ns"], row["p99_ns"])
            deadline = f * 1e9 / r
            self.assertEqual(row["pass"], (row["p99_ns"] <= .2*p*deadline and
                                           row["max_ns"] <= .35*p*deadline))
        self.assertFalse(expected)
        self.assertEqual(data["pass"], all(c["pass"] for c in data["cells"]))

    def test_subdivision_preserves_reference(self):
        data = json.loads(subprocess.check_output([BINARY, "--smoke", "--sliced"]))
        self.assertTrue(data["reference_match"])
        self.assertGreaterEqual(data["compared_frames"], 12288)
        self.assertGreater(data["freeze_changes"], 0)
        self.assertEqual(data["max_deferred"], 96)
        self.assertLess(data["slices_per_hop"] + data["max_deferred"], 1024)
        for row in data["cells"]:
            self.assertTrue(1 <= row["peak_call"] <= row["calls"])
            self.assertLessEqual(row["first_ns"], row["max_ns"])
            self.assertIn("peak_slice", row)
            self.assertIn("peak_core_frames", row)
            self.assertLessEqual(row["p99_ns"], row["max_ns"])
        self.assertGreater(data["slices_per_hop"], 1)
        self.assertLess(data["slices_per_hop"], 1024)

    def test_timing_failures_survive_retries(self):
        from tools.host.schedule import summarize
        data = json.loads(subprocess.check_output([BINARY, "--smoke", "--sliced"]))
        for c in data["cells"]:
            c.update(p99_ns=1, max_ns=2, misses=0, **{"pass": True})
        data["pass"] = True
        data["smoke"] = False
        failed = json.loads(json.dumps(data))
        failed["cells"][0]["max_ns"] = 1000000
        self.assertFalse(summarize([failed, data, data])["pass"])
        self.assertTrue(summarize([data]*3)["pass"])
        data["cells"].pop()
        with self.assertRaises(ValueError):
            summarize([data]*3)

    @unittest.skipUnless(sys.platform == "darwin", "Mach pacing")
    def test_paced_probe(self):
        data = json.loads(subprocess.check_output([BINARY, "--paced", "--smoke", "--sliced"]))
        self.assertTrue(data["paced"])
        self.assertEqual(len(data["cells"]), 84)
        for row in data["cells"]:
            self.assertGreater(row["periods"], 0)
            self.assertGreaterEqual(row["max_wake_late_ns"], 0)
            self.assertLessEqual(row["interrupted_calls"], row["calls"])
            self.assertIsInstance(row["peak_interrupted"], bool)
            self.assertEqual(row["pass"], row["max_fraction"] <= .35*row["instances"]
                             and row["p99_fraction"] <= .2*row["instances"]
                             and not row["late_periods"])

    def test_paced_summary_rejects_missing_or_late_periods(self):
        from tools.host.schedule import summarize
        data = json.loads(subprocess.check_output([BINARY, "--smoke", "--sliced"]))
        data.update(smoke=False, paced=True, **{"pass": True})
        for row in data["cells"]:
            row.update(p99_ns=1, max_ns=2, misses=0, **{"pass": True})
        with self.assertRaises(ValueError):
            summarize([data]*3, paced=True)
        for row in data["cells"]:
            row["periods"] = row["calls"] // (2 if row["split"] == 32 else 1)
        self.assertTrue(summarize([data]*3, paced=True)["pass"])
        data["cells"][0]["late_periods"] = 1
        self.assertFalse(summarize([data]*3, paced=True)["pass"])

    def test_buffered_conversion_and_spectral_streams(self):
        for mode in ("--conversion", "--sliced"):
            with self.subTest(mode=mode):
                data = json.loads(subprocess.check_output([BINARY, "--smoke", "--buffered", mode]))
                self.assertEqual(data["buffer_frames"], 4)
                self.assertEqual(len(data["cells"]), 84)
                self.assertEqual([r["rate"] for r in data["alignment"]], [44100, 48000, 96000])
                for row in data["alignment"]:
                    self.assertGreaterEqual(row["matched_frames"], 12 * 1024 * row["rate"] / 32000)
                    self.assertEqual(row["peak_frame"], row["direct_peak_frame"] + 4)
                    self.assertLessEqual(row["peak_frame"] + (row["rate"]+999)//1000,
                                         round(.004*row["rate"]))
                    self.assertEqual(row["max_pending"], 4)
                    self.assertLessEqual(row["max_extra_work"], 4)
                for rate in (44100,48000,96000):
                    for count in (1,2):
                        for split in (1,2,4,8,16,32,63,64):
                            rows = [c for c in data["cells"] if
                                    (c["rate"],c["instances"],c["split"]) == (rate,count,split)]
                            self.assertEqual(sum(c["stereo_hops"] for c in rows), 8)
                            self.assertEqual(sum(c["input_hops"] for c in rows), 8)
                for row in data["cells"]:
                    self.assertGreater(row["input_hops"], 0)
                    self.assertLessEqual(row["max_pending"], 4)
                    if row["frames"] <= 4:
                        self.assertGreater(row["queued_calls"], row["calls"] * .9)
                    else:
                        self.assertGreater(row["stereo_hops"], 0)
                        self.assertEqual(row["queued_calls"], 0)

    def test_buffered_reports_require_alignment_and_complete_service(self):
        from tools.host.schedule import summarize
        proc = subprocess.run([BINARY, "--sliced", "--buffered"], capture_output=True)
        data = json.loads(proc.stdout)
        self.assertEqual(proc.returncode, int(not data["pass"]))
        result = summarize([data]*3, buffered=True)
        self.assertEqual(result["pass"], data["pass"])
        with self.assertRaises(ValueError):
            summarize([data]*3)
        for group, field in (("alignment", "matched_frames"), ("alignment", "peak_frame"),
                             ("cells", "input_hops"), ("cells", "queued_calls"),
                             ("cells", "peak_call"), ("cells", "first_input_frame")):
            with self.subTest(field=field), self.assertRaises(ValueError):
                bad = json.loads(proc.stdout)
                bad[group][0][field] = 1 if field == "first_input_frame" else 0
                summarize([bad, data, data], buffered=True)
        data["cells"][1]["stereo_hops"] -= 1
        with self.assertRaises(ValueError):
            summarize([data]*3, buffered=True)

    def test_cold_start_includes_the_first_input(self):
        for flags in ([], ["--buffered"]):
            data = json.loads(subprocess.check_output([BINARY, "--smoke", "--sliced", *flags]))
            for row in data["cells"]:
                expected = 0 if row["frames"] == row["split"] else row["split"]
                self.assertEqual(row["first_input_frame"], expected)
                self.assertTrue(0 <= row["peak_conversions"] <= row["frames"] + data["buffer_frames"])
                if not flags:
                    self.assertEqual(row["peak_conversions"], row["frames"])
