"""Independent saved-project assertions for the two-instance DAW cycle."""
import math
import json
import hashlib
import struct
import wave
from array import array



# Component state sizes (version 4) the private copy-control plug-in writes:
# the default session, one held sound and two held sounds. Keep
# tools/host/TagMonitor.cpp in step.
COPY_SIZES={146,131031,261864}

def recorded(lanes):
    by_id={lane["param"]:lane["points"] for lane in lanes}
    if len(lanes)!=12 or set(by_id)!={f"plugin_track_0_{i}" for i in range(12)}:
        raise ValueError("Expected exactly the twelve musical lanes")
    for name,points in by_id.items():
        times=[p["time"] for p in points]
        values=[p["value"] for p in points]
        if (not times or times!=sorted(times) or any(not math.isfinite(t) or t<0 for t in times)
            or any(not 0<=v<=1 for v in values) or len(set(values))<2):
            raise ValueError(f"Missing or malformed recorded gesture on {name}")
    trigger=[p["value"] for p in by_id["plugin_track_0_10"]]
    if not any(v>=.5 for v in trigger) or trigger[-1]>=.5:
        raise ValueError("Missing Trigger release")
    def steps(i):
        points=by_id[f"plugin_track_0_{i}"]
        return {math.ceil(p["time"]*44100) for j,p in enumerate(points) if j and p["value"]!=points[j-1]["value"]}
    if not steps(0).intersection(steps(1)):
        raise ValueError("No paired diagonal move")
    return by_id


def compare_project(before,after):
    def canonical(tracks):
        if len(tracks)!=2 or any(len({t[k] for t in tracks})!=2 for k in ("id","active","point")):
            raise ValueError("Lost an independent sound")
        return {t["id"]:(t["active"],t["point"],t["bypass"],
                {lane["param"]:[(p["time"],p["value"]) for p in lane["points"]]
                 for lane in t["lanes"]}) for t in tracks}
    if [t["id"] for t in before] != [t["id"] for t in reversed(after)]:
        raise ValueError("Expected reverse save order")
    if {t["bypass"] for t in before}!={False,True}:
        raise ValueError("Expected only one bypassed track")
    if canonical(before)!=canonical(after):
        raise ValueError("Project changed on reopen")


def compare_export_audio(live, export, normalize):
    """Compare aligned interleaved audio at its original gain, including the tail."""
    if normalize or not live or len(live)!=len(export) or len(live)%2:
        raise ValueError("Wrong export settings or length")
    if any(not math.isfinite(x) for buf in (live,export) for x in buf):
        raise ValueError("Non-finite audio")
    levels=[]
    for channel in range(2):
        rms=[]
        for buf in (live,export):
            samples=buf[channel::2]
            rms.append(math.sqrt(sum(x*x for x in samples)/len(samples)))
        if min(rms)<=10**(-90/20):
            raise ValueError("Missing held signal")
        delta=20*math.log10(rms[1]/rms[0])
        if abs(delta)>1:
            raise ValueError(f"Channel {channel} level changed by {delta:.3f} dB")
        levels.append(delta)
    if abs(levels[0]-levels[1])>1:
        raise ValueError("Stereo balance changed")
    return levels


def delivered(lanes, points):
    """Check the first playable sample at or after each recorded edit."""
    if any(not 100<=pid<=119 or not 0<=v<=1 for _,pid,v in points):
        raise ValueError("Invalid parameter or automation value")
    for name,lane in recorded(lanes).items():
        pid=100+int(name.split("_")[-1])
        timeline={}
        for i,point in enumerate(lane):
            # OpenStudio evaluates a continuous lane at the sample instant.
            # A gesture knot between frames may already be on the next ramp.
            t=math.ceil((point["time"]-1e-12)*44100)
            value=point["value"]
            if pid<=108 and i+1<len(lane):
                following=lane[i+1]
                if point["time"] < t/44100 < following["time"]:
                    fraction=(t/44100-point["time"])/(following["time"]-point["time"])
                    value+=fraction*(following["value"]-value)
            timeline[t]=value
        received=[(t,v) for t,p,v in points if p==pid]
        previous=None
        for t,v in timeline.items():
            if previous is not None and abs(v-previous)>1e-6:
                if not any(abs(sample-t)<=1 and abs(value-v)<1e-6 for sample,value in received):
                    raise ValueError(f"Missing {pid} at frame {t} with value {v}")
            previous=v
    return len(points)


def fingerprint(blob, key, lanes, tag):
    # Both records must actually contain this track's independent source.
    if blob[17]!=1:
        raise ValueError("Missing marked sound")
    start=18
    track=dict(id=key,bypass=bool(blob[16]),lanes=lanes)
    for name in ("active","point"):
        # State v4 sound: 3 flags, 9 values, Sync, 3 scatter values, Tape,
        # Feedback boost, Envelope, capture length.
        end=start+128+struct.unpack_from("<I",blob,start+124)[0]
        sound=blob[start:end]
        if sound[:3]!=bytes([0,0,1]) or sound[128]!=1:
            raise ValueError("Expected frozen Granular audio")
        frames=struct.unpack_from("<I",sound,135)[0]
        if frames!=32696 or len(sound)!=139+4*frames:
            raise ValueError("Incomplete native capture")
        for c,f in enumerate(tag):
            pcm=array("h",sound[139+2*c*frames:139+2*(c+1)*frames])
            def energy(hz):
                angle=math.tau*hz/32000
                return abs(sum(x*complex(math.cos(angle*i),math.sin(angle*i)) for i,x in enumerate(pcm)))
            if energy(f)<frames*50 or energy(f)<10*energy(f*3 if f<600 else f/3):
                raise ValueError(f"Missing source tag {f} Hz in {name}")
        track[name]=hashlib.sha256(sound).hexdigest()
        start=end
    if start!=len(blob):
        raise ValueError("Unexpected trailing sound")
    return track


def playback(root, phase, lanes, trace_summary):
    log=(root/(phase+".log")).read_text()
    parts=log.split("AUDIO ")[1:]
    if len(parts)!=2 or log.count("CMLS_BEGIN")!=2 or log.count("CMLS_END")!=2:
        raise ValueError("Incomplete two-instance trace")
    outputs={}
    for part in parts:
        path=part.splitlines()[0]
        rows=part.split("CMLS_BEGIN")[1].split("CMLS_END")[0].splitlines()
        stats=trace_summary(rows)
        sizes=[int(line.split()[3]) for line in rows if line.startswith("P ")]
        starts=[]
        pos=0
        for n in sizes:
            starts.append(pos)
            pos+=n
        buf=array("f",(root/path.split("/")[-1]).read_bytes())
        if len(buf)!=pos*4 or pos<308876 or any(buf[0:4*44100:4]) or any(buf[1:4*44100:4]):
            raise ValueError("Expected full playback starting on silence")
        bypass=stats["bypass_calls"]==stats["calls"]
        audio=array("f", (x for i,x in enumerate(buf) if i%4>=2))
        if bypass:
            if any(audio) or any(buf):
                raise ValueError("Bypass leaked held audio")
        else:
            if not any(audio[:88200]) or not any(buf[4*44100::4]):
                raise ValueError("Missing held sound or musical input")
            if stats["bypass_calls"]:
                raise ValueError("Bypass affected both instances")
            count=delivered(lanes,[(starts[b]+off,p,v) for b,p,off,v in stats["points"] if sizes[b]])
        outputs[bypass]=audio[352:617752]
    if set(outputs)!={True,False}:
        raise ValueError("Expected one bypassed track")
    return outputs[False],count


def verify_cycle(root, history_state, trace_summary, compare_audio):
    def read(file):
        return json.loads((root/file).read_text())
    ids=[t["id"] for t in read("CumulusProbe.osproj")["tracks"]]
    saved=read("Held.osproj")["tracks"]
    if [t["id"] for t in saved]!=ids[::-1]:
        raise ValueError("Unexpected saved track order")
    lanes=read("recorded-lanes.json")
    recorded(lanes)
    def track(phase,key,automated):
        return fingerprint(history_state(root,phase+"-"+key),key,
                           automated if key==ids[0] else [],(220,330) if key==ids[0] else (660,880))
    before=[track("saved",key,lanes) for key in ids]
    for t in saved:
        if t["trackFXStates"]!=[read("saved-"+t["id"]+".json")["data"]]:
            raise ValueError("Host changed the saved state")
    for phase in ("held","print","candidate"):
        session=read(phase+".json")
        for name in ("lanes","afterLanes"):
            compare_project(before,[track(phase,key,session[name]) for key in ids[::-1]])
    route=read("held_render_route_report.json")
    if (route["trimmedStartupLatencySamples"]!=176 or
        {t["id"] for t in route["tracks"] if t["trackFxCount"]==1 and t["masterSendEnabled"]}!=set(ids)):
        raise ValueError("Unexpected render routing")
    with wave.open(str(root/"held.wav")) as wav:
        if wav.getparams()[:4]!=(2,3,44100,308700):
            raise ValueError("Expected six seconds plus one second tail")
        raw=wav.readframes(308700)
    pcm=array("f",(int.from_bytes(raw[i:i+3],"little",signed=True)/8388608 for i in range(0,len(raw),3)))
    if read("candidate_render_route_report.json")["normalize"]:
        raise ValueError("Unexpected candidate normalization")
    with wave.open(str(root/"candidate.wav")) as candidate:
        if candidate.getparams()[:4]!=(2,3,44100,308700) or candidate.readframes(308700)!=raw:
            raise ValueError("Release export differs from traced render")
    live,n=playback(root,"held",lanes,trace_summary)
    offline,m=playback(root,"print",lanes,trace_summary)
    results=dict(tracks=before,live_points=n,offline_points=m,
                 levels_db=compare_export_audio(live,pcm,route["normalize"]),
                 render=compare_audio(live,offline),wav=compare_audio(offline,pcm))
    (root/"project-summary.json").write_text(json.dumps(results,indent=2))
    return results


def callback_limits(instances,p99_ns,peak_ns,misses):
    # Compare integer nanoseconds to the exact 64/96000 second budget.
    return (instances in (1,2) and misses==0 and 0<p99_ns<=peak_ns and
            p99_ns*96000*100<=20*instances*64*10**9 and
            peak_ns*96000*100<=35*instances*64*10**9)


def score_stress(folder):
    import csv
    import re
    from collections import Counter
    pattern=r"periods 2700000 late (\d+) max_wake_ns (\d+) tick_ns (\d+)/(\d+)"
    match=re.fullmatch(pattern,(folder/"run.log").read_text().strip())
    if not match:
        raise ValueError("Missing 30-minute pacing log")
    late,wake,num,den=map(int,match.groups())
    raw=(folder/"ticks.bin").read_bytes()
    if len(raw)!=2700000*32 or min(num,den)<=0:
        raise ValueError("Missing callback times")
    with (folder/"events.csv").open() as stream:
        events=list(csv.DictReader(stream))
    counts=Counter(e["action"] for e in events)
    closed=[int(e["value"]) for e in events if e["action"]=="close" and int(e["block"])>=15000]
    workload=(counts==dict(open=180,close=180,stall=90,save=3600,quality=90)
              and [int(e["value"]) for e in events if e["action"]=="quality"]==[i%4 for i in range(1,91)])
    frozen_saves=sum(int(e["value"])>146 for e in events if e["action"]=="save")
    result=dict(held_saves=frozen_saves,rate=96000,frames=64,callbacks=2700000,late_periods=late,max_wake_ns=wake,
                events=counts,workload=workload,closed_footprint_delta=closed[-1]-closed[0],timing={})
    cold=[]
    hist=[Counter() for _ in range(3)]
    peaks=[(0,0)]*3
    misses=[0]*3
    previous=0
    over=0
    for i,(start,mid,end,deadline) in enumerate(struct.iter_unpack("=QQQQ",raw)):
        if not previous<=start<=mid<=end:
            raise ValueError("Invalid callback order")
        previous=end
        over+=end>deadline
        for j,t in enumerate((mid-start,end-mid,end-start)):
            ns=((t+1)*num+den-1)//den
            if not i:
                cold.append(ns)
            if i>=15000:
                hist[j][ns]+=1
            if ns>peaks[j][0]:
                peaks[j]=(ns,i)
            misses[j]+=ns*96000>64*10**9
    for j,name in enumerate(("a","b","pair")):
        target=math.ceil(.99*(2700000-15000))
        for ns,count in sorted(hist[j].items()):
            target-=count
            if target<=0:
                break
        peak,block=peaks[j]
        result["timing"][name]=dict(cold_ns=cold[j],p99_ns=ns,max_ns=peak,peak_block=block,misses=misses[j],
            p99_fraction=ns*96000/64e9,max_fraction=peak*96000/64e9,
            passed=callback_limits(2 if j==2 else 1,ns,peak,misses[j]))
    result["late_at_exit"]=over
    result["passed"]=workload and not late and not over and all(x["passed"] for x in result["timing"].values())
    (folder/"timing.json").write_text(json.dumps(result,indent=2))
    return result["passed"]


def native_counters(samples):
    if len(samples)<2:
        raise ValueError("Missing telemetry")
    keys=("audioDeviceXRunCount","audioHostXRunCount","oversizedAudioCallbackCount",
          "audioDeviceErrorCount","audioDeviceStartCount","audioDeviceStopCount",
          "deviceOutputNonFiniteSampleCount","deviceOutputDiscontinuityCandidateCount",
          "playbackStreamingContinuityConcealmentCount","playbackOuterLockContinuityConcealmentCount")
    for i,s in enumerate(samples):
        if (s.get("sampleRate")!=96000 or s.get("blockSize")!=64 or s.get("activeOutputChannels")!=2
            or s.get("audioDeviceXRunTelemetrySupported") is not True
            or any(type(s.get(k))!=int or s[k]<0 or (i and s[k]<samples[i-1][k])
                   for k in (*keys,"lastCallbackCounter"))):
            raise ValueError("Invalid or missing device counters")
    delta={k:samples[-1][k]-samples[0][k] for k in keys}
    callbacks=samples[-1]["lastCallbackCounter"]-samples[0]["lastCallbackCounter"]
    return dict(callbacks=callbacks,delta=delta,driver_supported=all(
        s.get("audioDriverXRunTelemetrySupported") is True for s in samples),
        timing_available=all(s.get("audioCallbackTimingAvailable") is True for s in samples),
        clean_counters=callbacks>0 and not any(delta.values()))


def busy_windows(start, windows, end):
    """Partition cumulative counters by observed API windows, including gaps."""
    def counters(snapshot):
        tracks = snapshot["playbackTracks"]
        values = {t["trackId"]: t["pluginBusySkipCount"] for t in tracks}
        clock = snapshot["lastCallbackCounter"]
        if not tracks or len(values) != len(tracks) or any(
                type(v) != int or v < 0 for v in [clock, *values.values()]):
            raise ValueError("Invalid track telemetry")
        return clock, values

    def boundaries():
        for window in windows:
            yield "outside", window["before"]
            yield window["action"], window["after"]
        yield "outside", end

    totals = {}
    t0, before = counters(start)
    for action, sample in boundaries():
        t1, after = counters(sample)
        if t1 < t0 or before.keys() != after.keys() or any(after[k] < before[k] for k in before):
            raise ValueError("Track change or counter reset")
        row = totals.setdefault(action, dict(count=0, callbacks=0, skips=dict.fromkeys(before, 0)))
        row["count"] += 1
        row["callbacks"] += t1 - t0
        for k in before:
            row["skips"][k] += after[k] - before[k]
        t0, before = t1, after
    return totals


def callback_diagnostics(samples):
    """OpenStudio compact polls have lifetime counts. Only full snapshots have a histogram."""
    if not any(s.get("audioCallbackTimingAvailable") is True for s in samples):
        return None

    def number(s, key, integer=False):
        value = s.get(key)
        if (type(value) not in ((int,) if integer else (float, int))
                or not math.isfinite(value) or value < 0):
            raise ValueError(f"Missing or invalid {key}")
        return value

    changes = {}
    for key, name in (("lifetimeAudioCallbackDeadlineMissCount", "deadline_misses"),
                      ("audioCallbackArrivalGapCount", "arrival_gaps")):
        values = [number(s, key, True) for s in samples]
        if any(a > b for a,b in zip(values, values[1:])):
            raise ValueError(f"Reset {key}")
        changes[name] = values[-1] - values[0]
    for s in samples:
        if s.get("audioCallbackTimingAvailable") is not True:
            raise ValueError("Callback timing availability changed")
        number(s, "lastAudioCallbackProcessMs")
    end = samples[-1]
    window = dict(seconds=number(end, "audioCallbackWindowSeconds", True),
                  callbacks=number(end, "audioCallbackWindowCallbackCount", True),
                  bin_ms=number(end, "audioCallbackWindowHistogramBinWidthMs"),
                  overflow=number(end, "audioCallbackWindowHistogramOverflowCount", True),
                  p99_ms=number(end, "audioCallbackWindowP99Ms"),
                  max_ms=number(end, "audioCallbackWindowMaxMs"))
    if not all(window[k] > 0 for k in ("seconds","callbacks","bin_ms","max_ms","p99_ms")):
        raise ValueError("Empty callback timing window")
    return dict(**changes, ending_window=window,
                session_max_ms=number(end, "audioCallbackSessionMaxProcessMs"))


def copy_control(windows, records):
    """Join each returned component's sequence number with its stream write timer."""
    copies = [w for w in windows if w["action"] == "copy"]
    # The returned payload identifies which writes the driver requested.
    # Keep setup/teardown writes in the raw log, outside this observation.
    if not copies or [r[0] for r in records] != list(range(len(records))):
        raise ValueError("Missing or duplicate control records")
    first = copies[0]["index"]
    records = records[first:first+len(copies)]
    if len(copies) != len(records):
        raise ValueError("Incomplete control writes")
    by_size = {}
    for window, (index, size, ns) in zip(copies, records):
        if (window["index"],window["size"]) != (index,size):
            raise ValueError("Control stream mismatch")
        by_size.setdefault(size, []).append(ns)
        window["action"] = f"copy_{size}"
    if set(by_size) != COPY_SIZES:
        raise ValueError("Incomplete control sizes")
    return {str(n): dict(count=len(values), max_write_ns=max(values),
                         mean_write_ns=sum(values)/len(values)) for n,values in by_size.items()}


def save_breakdown(log, payload_sizes):
    """Match the held component saves, excluding tag and empty insertion snapshots."""
    rows = []
    sizes = []
    for line in log.splitlines():
        if not line.startswith("C6_STATE_NS "):
            continue
        size, component, encoding, xml, total = map(int, line.split()[1:])
        if size in (0,146):
            continue
        sizes.append(size)
        other = total - component - encoding - xml
        if min(component, encoding, xml, other) < 0:
            raise ValueError("Overlapping save intervals")
        rows.append((component, encoding, xml, other, total))
    if not sizes or sorted(sizes) != sorted(payload_sizes):
        raise ValueError("State timings do not match held saves")
    names = ["component","encoding","xml","other","total"]
    return dict(count=len(rows),
                mean_us={name:sum(values)/len(rows)/1000 for name,values in zip(names,zip(*rows))},
                over_period=sum(row[-1]*96000 > 64*10**9 for row in rows))


def fault_trace(start, end):
    """Subtract immutable diagnostic prefixes, rejecting truncation and lost events."""
    lo, hi = start["lastCallbackCounter"], end["lastCallbackCounter"]

    def events(a, b, count, field):
        before, after = a.get(field), b.get(field)
        if (not isinstance(before, list) or not isinstance(after, list)
                or len(before) != a.get(count) or len(after) != b.get(count)
                or after[:len(before)] != before):
            raise ValueError(f"Incomplete {field}")
        rows = after[len(before):]
        if field == "tailResetEvents":
            clocks = rows
        else:
            if not all(isinstance(r, dict) for r in rows):
                raise ValueError(f"Invalid {field}")
            clocks = [r.get("callback") for r in rows]
        if any(type(c) is not int or not lo < c <= hi for c in clocks) or clocks != sorted(clocks):
            raise ValueError(f"Invalid callback in {field}")
        return rows

    arrivals = events(start, end, "audioCallbackArrivalGapCount", "arrivalEvents")
    for event in arrivals:
        for field in ("entryMs", "gapMs", "previousProcessMs"):
            value = event.get(field)
            if type(value) not in (int, float) or not math.isfinite(value) or value < 0:
                raise ValueError(f"Invalid {field}")

    def tracks(s):
        values = {t["trackId"]: t for t in s["playbackTracks"]}
        if not values or len(values) != len(s["playbackTracks"]):
            raise ValueError("Missing or duplicate track")
        return values
    initial, final = tracks(start), tracks(end)
    if initial.keys() != final.keys():
        raise ValueError("Changed tracks")
    results = {}
    for key, a in initial.items():
        b = final[key]
        skips = events(a, b, "pluginBusySkipCount", "busyEvents")
        if any(type(row.get("tailReset")) is not bool for row in skips):
            raise ValueError("Missing reset flag")
        results[key] = dict(skips=skips, tail_resets=events(a, b, "tailResetCount", "tailResetEvents"))
    return dict(arrivals=arrivals, tracks=results)


def serial_tracks(data, start, end, ids):
    """Check every serial track on (start, end]. Times are relative to callback entry."""
    from collections import Counter
    header = struct.Struct("<8sQQQ")
    row = struct.Struct("<QqIIII")
    if len(data) < header.size:
        raise ValueError("Missing serial track header")
    magic, hz, count, lost = header.unpack_from(data)
    if (magic != b"OSTRK001" or not hz or lost or
            len(data) != header.size + count * row.size):
        raise ValueError("Invalid or truncated serial track trace")
    lo, hi = start["lastCallbackCounter"], end["lastCallbackCounter"]
    if hi <= lo or len(ids) != 3 or len(set(ids)) != 3:
        raise ValueError("Expected two effects and a monitor over a nonempty interval")

    def keys(snapshot):
        tracks = snapshot["playbackTracks"]
        by_key = {int(t["serialTrackKey"]): t["trackId"] for t in tracks}
        if len(tracks) != 3 or set(by_key.values()) != set(ids) or 0 in by_key:
            raise ValueError("Missing or ambiguous serial track identity")
        return by_key

    by_key = keys(start)
    if by_key != keys(end):
        raise ValueError("Track identities changed")
    # The first two IDs are the project effects. Measure elapsed wall time
    # across them, including any host work between the two track calls.
    a, b, monitor = ids
    names = (*ids, "pair")
    hist = {name: Counter() for name in names}
    peaks = {name: (0, 0) for name in names}
    misses = dict.fromkeys(names, 0)
    late_blocks = 0
    period = hz * 64

    def record(name, duration, finish, callback):
        hist[name][duration] += 1
        if duration > peaks[name][0]:
            peaks[name] = (duration, callback)
        if finish * 96000 > period:
            misses[name] += 1

    expected = lo + 1
    last_callback = 0
    previous_finish = 0
    block = {}
    for callback, key, begin, finish, frames, rate in row.iter_unpack(memoryview(data)[header.size:]):
        if callback < last_callback:
            raise ValueError("Reordered serial track callbacks")
        last_callback = callback
        if not lo < callback <= hi:
            continue
        name = by_key.get(key)
        if (callback != expected or not name or name in block or frames != 64 or rate != 96000
                or finish <= begin or (block and begin < previous_finish)):
            raise ValueError(f"Invalid serial track coverage at callback {callback}, expected {expected}")
        previous_finish = finish
        block[name] = (begin, finish)
        record(name, finish - begin, finish, callback)
        if len(block) == 3:
            first = min(block[a][0], block[b][0])
            last = max(block[a][1], block[b][1])
            if first < block[monitor][0] < last:
                raise ValueError("Monitor interleaved with the effect pair")
            record("pair", last - first, last, callback)
            late_blocks += finish * 96000 > period
            block.clear()
            expected += 1
    if expected != hi + 1 or block:
        raise ValueError(f"Incomplete serial track coverage at callback {expected}")

    def stats(name):
        seen = 0
        for ticks, n in sorted(hist[name].items()):
            seen += n
            if seen * 100 >= 99 * (hi - lo):
                break
        peak, callback = peaks[name]
        instances = 2 if name == "pair" else 1
        headroom = (ticks * 96000 * 100 <= 20 * instances * period and
                    peak * 96000 * 100 <= 35 * instances * period)
        return dict(calls=hi-lo, p99_ticks=ticks, max_ticks=peak, peak_callback=callback,
                    p99_us=ticks*1e6/hz, max_us=peak*1e6/hz,
                    p99_fraction=ticks*96000/period, max_fraction=peak*96000/period,
                    deadline_misses=misses[name], within_budget=headroom)

    tracks = {name: stats(name) for name in ids}
    pair = stats("pair")
    return dict(callbacks=hi-lo, calls=(hi-lo)*3, ticks_per_second=hz,
                first_callback=lo+1, last_callback=hi, tracks=tracks, pair=pair,
                deadline_misses=late_blocks, late_calls=sum(misses[k] for k in ids),
                passed=not late_blocks and pair["within_budget"]
                       and tracks[a]["within_budget"] and tracks[b]["within_budget"])


def release_health(health, ids, start, end):
    """Bound C6 timing over all playback, including the measured interval."""
    def number(row, key, integer=True):
        v = row.get(key)
        if (type(v) not in ((int,) if integer else (int,float))
                or not math.isfinite(v) or v < 0):
            raise ValueError(f"Invalid playback health field {key}")
        return v

    calls = number(health,"calls")
    first, last = number(health,"first"), number(health,"last")
    tracks = health["tracks"]
    period = 64e6/96000
    peak = number(health,"maxUs",False)
    span = number(health,"serialMaxUs",False)
    # For nearest rank p99, at most floor(n/100) observations may exceed
    # the limit. The entire serial chain includes the monitor and host work.
    passed = (0 < first <= start < end <= last and calls == last-first+1
              and not any(number(health,k) for k in ("misses","gaps","invalid"))
              and 0 < span <= peak <= period and span <= period*.7
              and number(health,"serialOverBudget")*100 <= calls
              and len(tracks)==len(ids)==3 and {t["trackId"] for t in tracks}==set(ids))
    for track in tracks:
        passed &= (number(track,"calls")==calls and number(track,"trackFXCount")==1
                   and number(track,"pluginBusySkipCount")==0
                   and 0 < number(track,"maxUs",False) <= min(span,period*.35)
                   and number(track,"overBudget")*100 <= calls)
    return dict(health, passed=passed)
