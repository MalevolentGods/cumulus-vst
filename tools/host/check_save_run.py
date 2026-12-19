"""Check the C6 save regression independently of host release qualification."""
import hashlib
import json
from pathlib import Path
import struct
import sys
import zlib
from xml.etree import ElementTree

if __package__:
    from .journey import serial_tracks, release_health
    from .openstudio import juce_bytes
else:
    from journey import serial_tracks, release_health
    from openstudio import juce_bytes


def verify_parameters(state):
    values = state.findall("./OpenStudioHostParameters/Parameter")
    if (state.tag != "VST3PluginState"
            or sorted(int(p.attrib["id"]) for p in values) != list(range(100, 117))
            or any(not 0 <= float(p.attrib["value"]) <= 1 for p in values)):
        raise ValueError("Missing, duplicate or invalid VST3 parameter")


def clean_playback(telemetry):
    # Tagged audio can remain continuous across a skipped hardware cycle.
    timing = telemetry.get("callback_diagnostics", {})
    tracks = telemetry.get("fault_trace", {}).get("tracks", {})
    serial = telemetry.get("serial_tracks")
    release = telemetry.get("release_health")
    if release:
        return (release["passed"] and telemetry["clean_counters"]
                and not any(telemetry["plugin_skips"].values()) and not serial
                and telemetry["parallel_batches"] == telemetry["parallel_deadline_misses"] == 0)
    # Legacy save-only reports predate the split between serial and parallel paths.
    if "parallel_batches" in telemetry and not serial:
        return False
    return (telemetry["clean_counters"] and not any(telemetry["plugin_skips"].values())
            and telemetry.get("track_deadline_misses", 0) == 0
            and not telemetry.get("parallel_deadline_misses")
            and (serial is None or (serial["passed"] and not serial["live_late_calls_delta"]))
            and not timing.get("deadline_misses") and not timing.get("arrival_gaps")
            and not any(t["tail_resets"] for t in tracks.values()))


def verify_serial(data, run, ids, reported):
    """Replay the measured interval, then include playback startup and stop."""
    if hashlib.sha256(data).hexdigest() != reported["sha256"]:
        raise ValueError("Changed serial track trace")
    measured = serial_tracks(data, run["start"], run["end"], ids)
    if any(reported[k] != v for k,v in measured.items()):
        raise ValueError("Serial track timing disagrees with the native report")
    # OSTRK001 has a 32-byte header and 32-byte rows starting with callback ID.
    first, = struct.unpack_from("<Q", data, 32)
    last, = struct.unpack_from("<Q", data, -32)
    return serial_tracks(data, dict(run["start"], lastCallbackCounter=first-1),
                         dict(run["end"], lastCallbackCounter=last), ids)


def check(folder):
    result = json.loads((folder/"native.json").read_text())
    run = json.loads((folder/"c6.json").read_text())
    telemetry = result["telemetry"]
    if "release_health" in telemetry:
        project = json.loads((folder/"CumulusProbe.osproj").read_text())
        ids = [t["id"] for t in project["tracks"]]
        health = release_health(run["stopped"]["playbackHealth"], ids,
                                run["start"]["lastCallbackCounter"],run["end"]["lastCallbackCounter"])
        if ("windows" in run or run["stopped"]["transportPlaying"] or
                health != telemetry["release_health"] or (folder/"serial-tracks.bin").exists()):
            raise ValueError("Inconsistent Release playback evidence")
        print("Release playback health", health)
    if not (result["restored"] and run["done"] and result["seconds"] >= 32
            and run["saves"] >= 7
            and len(telemetry["plugin_skips"]) == 3):
        raise ValueError("Incomplete C6 state evidence")
    held_pairs = 0
    for i in range(run["saves"]):
        pair = json.loads((folder/"states"/f"{i}.json").read_text())["data"]
        if len(pair) != 2:
            raise ValueError("Expected two captured states")
        captures = []
        for state in pair:
            raw = juce_bytes(state)
            xml = ElementTree.fromstring(raw[8:].rstrip(b"\0"))
            verify_parameters(xml)
            component = juce_bytes(xml.findtext("IComponent"))
            if (len(component) < 122 or component[:4] != b"CMLS"
                    or int.from_bytes(component[8:12], "little") != len(component) - 16
                    or zlib.crc32(component[16:]) != int.from_bytes(component[12:16], "little")):
                raise ValueError(f"Invalid component at save {i}")
            freeze = float(xml.find("./OpenStudioHostParameters/Parameter[@id='109']").attrib["value"])
            if component[20] != (freeze >= 0.5):
                raise ValueError(f"Freeze disagrees with host at save {i}")
            if component[20]:
                captures.append(component[122:])
        if len(captures) == 2 and captures[0] != captures[1]:
            held_pairs += 1
        else:
            print("save",i,"held states",len(captures))
    if held_pairs != result["independent_held_pairs"]:
        raise ValueError("Held save count disagrees with the native report")
    print("independent held pairs",held_pairs,"of",run["saves"])
    print("verified parameter snapshots", run["saves"]*2)
    windows = telemetry.get("busy_windows", {})
    if windows:
        if windows["save"]["count"] != run["saves"]:
            raise ValueError("Missing save windows")
        for track, count in telemetry["plugin_skips"].items():
            if sum(w["skips"][track] for w in windows.values()) != count:
                raise ValueError("Unaccounted skips")
    for name, window in windows.items():
        print(name, window["count"], sum(window["skips"].values()), "skips")
    print("track skips", telemetry["plugin_skips"])
    print("continuous", result["continuous"], "clean counters", telemetry["clean_counters"])
    if "callback_diagnostics" in telemetry:
        print("callback timing", telemetry["callback_diagnostics"])
    if "serial_tracks" in telemetry:
        project = json.loads((folder/"CumulusProbe.osproj").read_text())
        ids = [t["id"] for t in project["tracks"]]
        full = verify_serial((folder/"serial-tracks.bin").read_bytes(), run, ids, telemetry["serial_tracks"])
        print("serial track timing including startup and stop", full)
        if not full["passed"]:
            return False
    if "fault_trace" in telemetry:
        print("fault trace", telemetry["fault_trace"])
    return held_pairs == run["saves"] and result["continuous"] and clean_playback(telemetry)


if __name__ == "__main__":
    sys.exit(int(not check(Path(sys.argv[1]))))
