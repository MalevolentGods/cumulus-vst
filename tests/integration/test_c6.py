import unittest
from tools.host.journey import callback_limits, native_counters

class StressTests(unittest.TestCase):
    def test_private_speaker_setup(self):
        from tools.host.openstudio import seed_speakers
        from xml.etree import ElementTree
        from pathlib import Path
        from tempfile import TemporaryDirectory
        from unittest.mock import patch
        with TemporaryDirectory() as path, patch("tools.host.openstudio.subprocess.check_output",
                                                return_value="44100 512"):
            root = Path(path)
            initial = seed_speakers(root)
            self.assertEqual(initial, dict(outputDevice="Mac Studio Speakers",sampleRate=44100,bufferSize=512))
            setup = ElementTree.parse(root/"profile/Library/OpenStudio/audio_device_settings.xml").getroot()
            self.assertEqual(setup.get("audioOutputDeviceName"),initial["outputDevice"])
            self.assertEqual(setup.get("audioDeviceRate"),"44100")
            self.assertEqual(setup.get("audioDeviceBufferSize"),"512")

    def test_limits(self):
        for n in (1,2):
            self.assertTrue(callback_limits(n,133333*n,233333*n,0))
            self.assertFalse(callback_limits(n,133334*n,233333*n,0))
            self.assertFalse(callback_limits(n,1,233334*n,0))
            self.assertFalse(callback_limits(n,1,1,1))

    def test_missing_telemetry(self):
        with self.assertRaises(ValueError):
            native_counters([{},{}])

    def test_counter_rollbacks_and_missing_timing(self):
        sample=dict(sampleRate=96000,blockSize=64,activeOutputChannels=2,
                    audioDeviceXRunTelemetrySupported=True,lastCallbackCounter=1,
                    audioDeviceXRunCount=0,audioHostXRunCount=0,oversizedAudioCallbackCount=0,
                    audioDeviceErrorCount=0,audioDeviceStartCount=1,audioDeviceStopCount=0,
                    deviceOutputNonFiniteSampleCount=0,deviceOutputDiscontinuityCandidateCount=0,
                    playbackStreamingContinuityConcealmentCount=0,playbackOuterLockContinuityConcealmentCount=0)
        end=dict(sample,lastCallbackCounter=5)
        result=native_counters([sample,end])
        self.assertEqual(result["callbacks"],4)
        self.assertFalse(result["timing_available"])
        self.assertFalse(result["driver_supported"])
        self.assertFalse(native_counters([sample,dict(end,audioHostXRunCount=1)])["clean_counters"])
        with self.assertRaises(ValueError):
            native_counters([end,sample])

    def test_busy_windows(self):
        from tools.host.journey import busy_windows
        def snapshot(a,b,clock):
            return dict(lastCallbackCounter=clock,playbackTracks=[
                dict(trackId=k,pluginBusySkipCount=v) for k,v in zip("ab",(a,b))])
        start=snapshot(0,1,10)
        end=snapshot(3,5,50)
        windows=[dict(action="save",before=snapshot(1,1,20),after=snapshot(3,2,30)),
                 dict(action="open",before=snapshot(3,4,35),after=snapshot(3,4,40))]
        report=busy_windows(start,windows,end)
        self.assertEqual(report["save"],dict(count=1,callbacks=10,skips={"a":2,"b":1}))
        self.assertEqual(report["outside"]["skips"],{"a":1,"b":3})
        self.assertEqual(report["outside"]["callbacks"],25)
        self.assertEqual(report["open"]["skips"],{"a":0,"b":0})
        missing=snapshot(3,4,40)
        missing["playbackTracks"].pop()
        for bad in (snapshot(2,4,40),snapshot(3,4,34),missing):
            with self.assertRaises(ValueError):
                busy_windows(start,[windows[0],dict(windows[1],after=bad)],end)

    def test_callback_diagnostics(self):
        from tools.host.journey import callback_diagnostics
        first=dict(audioCallbackTimingAvailable=True,lastAudioCallbackProcessMs=.04,
                   lifetimeAudioCallbackDeadlineMissCount=10,audioCallbackArrivalGapCount=2)
        end=dict(first,audioCallbackWindowSeconds=10,audioCallbackWindowCallbackCount=14990,
                 audioCallbackWindowHistogramBinWidthMs=.005,audioCallbackWindowP99Ms=.11,
                 audioCallbackWindowMaxMs=.35,audioCallbackSessionMaxProcessMs=.9,
                 audioCallbackWindowHistogramOverflowCount=0)
        self.assertIsNone(callback_diagnostics([dict(audioCallbackTimingAvailable=False)]*2))
        result=callback_diagnostics([first,first,end])
        self.assertEqual(result["ending_window"]["p99_ms"],.11)
        self.assertEqual(result["session_max_ms"],.9)
        self.assertEqual(result["deadline_misses"],0)
        late=dict(end,lifetimeAudioCallbackDeadlineMissCount=11)
        self.assertEqual(callback_diagnostics([first,late])["deadline_misses"],1)
        for bad in (dict(first,audioCallbackTimingAvailable=False),late,
                    dict(first,lastAudioCallbackProcessMs=float("nan"))):
            with self.assertRaises(ValueError):
                callback_diagnostics([first,bad,end])
        with self.assertRaises(ValueError):
            callback_diagnostics([first,first])

    def test_copy_control(self):
        from tools.host.journey import copy_control
        windows=[dict(action="copy",index=i,size=n) for i,n in enumerate([146,131031,261864])]
        records=[(0,146,120),(1,131031,10000),(2,261864,20000)]
        # The host can read the component once at insertion before transport.
        extra=[dict(w,index=w["index"]+1) for w in windows]
        inserted=[(0,261864,100),*((i+1,n,t) for i,n,t in records)]
        self.assertEqual(copy_control(extra,inserted)["146"]["count"],1)
        result=copy_control(windows,records)
        self.assertEqual(result["131031"]["max_write_ns"],10000)
        self.assertEqual(windows[2]["action"],"copy_261864")
        for bad in (records[:-1], records[::-1], [*records[:2],(2,146,350)]):
            with self.assertRaises(ValueError):
                copy_control([dict(w,action="copy") for w in windows],bad)

    def test_copy_sizes_match_producer(self):
        # The private copy-control plug-in writes the sizes the verifier
        # expects: the current default, single held and two-sound held states.
        import re
        from pathlib import Path
        from tools.host.journey import COPY_SIZES
        source=(Path(__file__).resolve().parents[2]/"tools/host/TagMonitor.cpp").read_text()
        sizes=[int(n) for n in re.search(r"sizes\[\]=\{([0-9,]+)\}",source)[1].split(",")]
        self.assertEqual(set(sizes),COPY_SIZES)
        self.assertIn(f"char payload[{max(COPY_SIZES)}]",source)

    def test_save_breakdown(self):
        from tools.host.journey import save_breakdown
        log="C6_STATE_NS 146 12 4 10 44\nC6_STATE_NS 131031 1000 2000 3000 8000\n"
        row=save_breakdown(log,[131031])
        self.assertEqual(row["mean_us"]["other"],2.)
        self.assertEqual(row["mean_us"]["total"],8.)
        for bad in ("",log*2,log.replace("8000","5000")):
            with self.assertRaises(ValueError):
                save_breakdown(bad,[131031])

    def test_saved_parameter_snapshot(self):
        from tools.host.check_save_run import verify_parameters
        from xml.etree import ElementTree as xml
        state=xml.Element("VST3PluginState")
        values=xml.SubElement(state,"OpenStudioHostParameters")
        for i in range(100,120):
            xml.SubElement(values,"Parameter",id=str(i),value="0.5")
        verify_parameters(state)
        for invalid in ("nan","-0.1","1.01"):
            values[0].set("value",invalid)
            with self.assertRaises(ValueError):
                verify_parameters(state)
        values[0].set("value","0.5")
        values[0].set("id","101")
        with self.assertRaises(ValueError):
            verify_parameters(state)
        values.remove(values[0])
        with self.assertRaises(ValueError):
            verify_parameters(state)

    def test_fault_trace(self):
        from tools.host.journey import fault_trace
        def snapshot(clock, gaps, skips, resets):
            return dict(lastCallbackCounter=clock, audioCallbackArrivalGapCount=3+len(gaps),
                        arrivalEvents=[dict(callback=1)]*3+gaps, playbackTracks=[
                            dict(trackId="a", pluginBusySkipCount=len(skips), busyEvents=skips,
                                 tailResetCount=len(resets), tailResetEvents=resets)])
        first = snapshot(10, [], [], [8])
        gap = dict(callback=15, gapMs=2.6, previousProcessMs=.04, entryMs=9000)
        busy = dict(callback=16, tailReset=True)
        end = snapshot(20, [gap], [busy], [8,16])
        report = fault_trace(first, end)
        self.assertEqual(report["arrivals"], [gap])
        self.assertEqual(report["tracks"]["a"], dict(skips=[busy], tail_resets=[16]))
        for bad in (dict(end, arrivalEvents=[]), dict(end, arrivalEvents=[*first["arrivalEvents"], dict(gap,callback=9)]),
                    dict(end, arrivalEvents=[*first["arrivalEvents"], dict(gap,gapMs=float("nan"))]),
                    dict(end, arrivalEvents=[*first["arrivalEvents"], 15]),
                    dict(end, playbackTracks=[]),
                    dict(end, playbackTracks=[dict(end["playbackTracks"][0], busyEvents=[])])):
            with self.assertRaises(ValueError):
                fault_trace(first, bad)

    def test_native_fault_gate(self):
        from tools.host.check_save_run import clean_playback
        trace = dict(tracks={"a": dict(tail_resets=[], skips=[])}, arrivals=[])
        timing = dict(deadline_misses=0, arrival_gaps=0)
        telemetry = dict(clean_counters=True, plugin_skips={"a":0},
                         callback_diagnostics=timing, fault_trace=trace)
        self.assertTrue(clean_playback(telemetry))
        self.assertFalse(clean_playback(dict(telemetry,parallel_deadline_misses=1)))
        self.assertFalse(clean_playback(dict(telemetry,track_deadline_misses=None,parallel_batches=12)))
        serial=dict(passed=True, live_late_calls_delta=0)
        measured=dict(telemetry,track_deadline_misses=0,serial_tracks=serial)
        self.assertTrue(clean_playback(measured))
        self.assertFalse(clean_playback(dict(measured,serial_tracks=dict(serial,passed=False))))
        self.assertFalse(clean_playback(dict(measured,serial_tracks=dict(serial,live_late_calls_delta=1))))
        self.assertFalse(clean_playback(dict(telemetry, plugin_skips={"a":1})))
        for key in timing:
            self.assertFalse(clean_playback(dict(telemetry, callback_diagnostics={**timing,key:1})))
        trace["tracks"]["a"]["tail_resets"].append(42)
        self.assertFalse(clean_playback(telemetry))

    def test_serial_tracks(self):
        from tools.host.journey import serial_tracks
        import struct
        ids = ("a", "b", "monitor")
        keys = (42, -91, 7)
        def snapshot(clock):
            return dict(lastCallbackCounter=clock, playbackTracks=[
                dict(trackId=t, serialTrackKey=str(k)) for t,k in zip(ids,keys)])
        def trace(rows, dropped=0):
            return (struct.pack("<8sQQQ", b"OSTRK001", 24000000, len(rows), dropped)
                    + b"".join(struct.pack("<QqIIII", *row) for row in rows))
        def block(c):
            return [(c,42,100,1100,64,96000), (c,-91,1300,3300,64,96000),
                    (c,7,3500,3600,64,96000)]
        def score(data):
            return serial_tracks(data, snapshot(10), snapshot(12), ids)
        rows = block(11)+block(12)
        result = score(trace(block(10)+rows+block(13)))
        self.assertTrue(result["passed"])
        self.assertEqual(result["calls"], 6)
        self.assertEqual(result["pair"]["max_ticks"], 3200)
        self.assertEqual(result["tracks"]["a"]["p99_ticks"], 1000)
        self.assertEqual(result["pair"]["max_fraction"], .2)
        self.assertEqual(result["deadline_misses"], 0)
        for data in (b"", trace([]), trace(rows,1), trace(rows)[:-1],
                     trace(rows[1:]), trace(rows+rows[-1:]), trace(block(11)*2),
                     trace([rows[0],rows[0],*rows[2:]]),
                     trace([(11,42,100,1350,64,96000),*rows[1:]]),
                     trace([(11,42,100,100,64,96000),*rows[1:]]),
                     trace([(11,42,10,100,32,96000),*rows[1:]])):
            with self.assertRaises(ValueError):
                score(data)
        # A fast monitor may finish late even when both effects are in budget.
        late = score(trace([*rows[:-1], (12,7,15901,16001,64,96000)]))
        self.assertFalse(late["passed"])
        self.assertEqual(late["deadline_misses"], 1)
        self.assertEqual(late["tracks"]["monitor"]["deadline_misses"], 1)
        # Pair spans include intervening host work.
        slow = score(trace([rows[0], (11,-91,12000,14000,64,96000),
                            (11,7,14001,14101,64,96000), *rows[3:]]))
        self.assertFalse(slow["passed"])
        self.assertEqual(slow["deadline_misses"], 0)
        self.assertEqual(slow["pair"]["peak_callback"], 11)

    def test_saved_serial_evidence(self):
        from tools.host.check_save_run import verify_serial
        from tools.host.journey import serial_tracks
        import hashlib
        import struct
        ids = ("a", "b", "monitor")
        tracks = [dict(trackId=name, serialTrackKey=str(i)) for i,name in enumerate(ids,1)]
        run = dict(start=dict(lastCallbackCounter=10, playbackTracks=tracks),
                   end=dict(lastCallbackCounter=11, playbackTracks=tracks))
        def trace(cold_finish):
            data = struct.pack("<8sQQQ", b"OSTRK001", 24000000, 6, 0)
            for callback in (10, 11):
                for k in range(1, 4):
                    finish = cold_finish if callback == 10 and k == 3 else k*200+100
                    data += struct.pack("<QqIIII",callback,k,k*200,finish,64,96000)
            return data
        data = trace(700)
        report = serial_tracks(data,run["start"],run["end"],ids)
        report["sha256"] = hashlib.sha256(data).hexdigest()
        self.assertTrue(verify_serial(data,run,ids,report)["passed"])
        with self.assertRaises(ValueError):
            verify_serial(data,run,ids,dict(report,calls=2))
        late = trace(16001)
        with self.assertRaises(ValueError):
            verify_serial(late,run,ids,report)
        report["sha256"] = hashlib.sha256(late).hexdigest()
        self.assertFalse(verify_serial(late,run,ids,report)["passed"])

    def test_release_health(self):
        from tools.host.journey import release_health
        ids = ["a","b","m"]
        tracks = [dict(trackId=i, calls=101, maxUs=60, overBudget=1,
                       pluginBusySkipCount=0, trackFXCount=1) for i in ids]
        health=dict(first=30,last=130,calls=101,misses=0,gaps=0,invalid=0,
                    maxUs=132, serialMaxUs=125, serialOverBudget=1, tracks=tracks)
        def score(**kw):
            return release_health(dict(health,**kw),ids,40,125)
        self.assertTrue(score()["passed"])
        for key,value in dict(first=41,last=124,calls=100,misses=1,gaps=1,invalid=1,
                              maxUs=667,serialMaxUs=467,serialOverBudget=2).items():
            self.assertFalse(score(**{key:value})["passed"])
        for key,value in dict(calls=100,trackId="b",pluginBusySkipCount=1,
                              trackFXCount=0,maxUs=234,overBudget=2).items():
            self.assertFalse(score(tracks=[dict(tracks[0],**{key:value}),*tracks[1:]])["passed"])
        with self.assertRaises(ValueError):
            score(maxUs=None)
