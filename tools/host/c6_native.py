"""OpenStudio C6 telemetry. Preserve partial observations when timing is unavailable."""
from array import array
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import wave
import zlib
from xml.etree import ElementTree
from openstudio import ROOT, DAW, HOST_HASH, BUNDLE_HASH, BINARY, PLUGIN, digest, launch, juce_bytes, seed_speakers, speaker_settings, verify_host
from journey import native_counters, busy_windows, callback_diagnostics, fault_trace, copy_control, save_breakdown, serial_tracks, release_health

TAG=ROOT/"build/VST3/Release/C6Tag.vst3"
TRACK_IDS=("6ef8bc9d-70ff-41bf-b850-87da9d677f3a","8140189f-694e-4356-8782-935801a79b68",
           "18cc7b70-e0d0-4141-a720-cb60116883fb")

def encode(data):
    alphabet=".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"
    bits=used=0
    result=[]
    for byte in data:
        bits|=byte<<used
        used+=8
        while used>=6:
            result.append(alphabet[bits&63])
            bits>>=6
            used-=6
    if used:
        result.append(alphabet[bits])
    return str(len(data))+"."+"".join(result)

def preset(quality):
    values=[.2,.4,.5,.95,.5,1.,.35,.93,.94]
    payload=struct.pack("<5B9dI",0,0,0,quality,0,*values,0)
    component=struct.pack("<4sHHII",b"CMLS",1,0,len(payload),zlib.crc32(payload))+payload
    state=ElementTree.Element("VST3PluginState")
    ElementTree.SubElement(state,"IComponent").text=encode(component)
    host=ElementTree.SubElement(state,"OpenStudioHostParameters")
    for i,v in enumerate(values+[0]*4):
        ElementTree.SubElement(host,"Parameter",id=str(100+i),value=str(v))
    xml=ElementTree.tostring(state)
    return encode(struct.pack("<4sI",b"VC2!",len(xml))+xml+b"\0")

def material(root,seconds):
    fixtures=ROOT/"artifacts/fixtures"
    inputs=[]
    for name in "PHT":
        with wave.open(str(fixtures/(name+"-stereo.wav"))) as src:
            if src.getparams()[:4]!=(2,2,32000,256000):
                raise ValueError("Unexpected source")
            inputs.append(src.readframes(256000))
    for n in (0,1):
        with wave.open(str(root/f"{n}.wav"),"wb") as out:
            out.setparams((2,2,32000,0,"NONE",""))
            for i in range(0,seconds+4,8):
                out.writeframesraw(inputs[(i//8+n)%3][:min(8,seconds+4-i)*32000*4])
    with wave.open(str(root/"2.wav"),"wb") as out:
        out.setparams((2,2,96000,0,"NONE",""))
        chunk=array("h",[0])*32768
        chunk[::2]=array("h",range(1,16385))
        for i in range(0,96000*(seconds+4),16384):
            chunk[1::2]=array("h",[1+i//16384])*16384
            out.writeframesraw(chunk[:2*min(16384,96000*(seconds+4)-i)])

def read_control(root, windows):
    copies=[w for w in windows if w["action"]=="copy"]
    for i,window in enumerate(copies):
        state=json.loads((root/"copies"/f"{i}.json").read_text())["data"]
        xml=ElementTree.fromstring(juce_bytes(state)[8:].rstrip(b"\0"))
        payload=juce_bytes(xml.findtext("IComponent"))
        if len(payload)<4 or any(payload[4:]):
            raise ValueError("Invalid control payload")
        window.update(index=int.from_bytes(payload[:4],"little"),size=len(payload))
    records=re.findall(r"C6_COPY (\d+) (\d+) (\d+)",(root/"c6.log").read_text())
    return copy_control(windows,[tuple(map(int,r)) for r in records])


def inspect(root,seconds):
    result=json.loads((root/"c6.json").read_text())
    if result.get("after")!=result["before"]:
        raise ValueError("Device restoration failed")
    if not result.get("done"):
        raise ValueError(result.get("error","Incomplete C6"))
    samples=[json.loads((root/"samples"/f"{i}.json").read_text()) for i in range(result["samples"])]
    observations=[result["start"],*[x["sample"] for x in samples],result["end"]]
    counters=native_counters(observations)
    if any(not x.get("transportPlaying") for x in observations):
        raise ValueError("Stopped transport")
    health=result.get("stopped",{}).get("playbackHealth")
    tracks=health["tracks"] if health else result["end"]["playbackTracks"]
    before={t["trackId"]:t["pluginBusySkipCount"] for t in result["start"]["playbackTracks"]}
    if health:
        before=dict.fromkeys(TRACK_IDS,0)  # fresh process, include cold calls
    skips={t["trackId"]:t["pluginBusySkipCount"]-before[t["trackId"]] for t in tracks}
    if any(v<0 for v in skips.values()):
        raise ValueError("Track busy counters reset")
    counters["plugin_skips"]=skips
    counters["max_poll_gap_seconds"]=max(b["elapsed"]-a["elapsed"] for a,b in zip(samples,samples[1:]))
    # OpenStudio's batch counters describe the parallel NAM executor only.
    def delta(key):
        values=[s["trackExecution"][key] for s in observations]
        if any(b<a for a,b in zip(values,values[1:])):
            raise ValueError(f"Track execution counter reset: {key}")
        return values[-1]-values[0]
    counters["parallel_deadline_misses"]=delta("deadlineMisses")
    counters["parallel_batches"]=delta("batches")
    counters["track_deadline_misses"]=None
    path=root/"serial-tracks.bin"
    if path.exists():
        serial=serial_tracks(path.read_bytes(),result["start"],result["end"],TRACK_IDS)
        serial["sha256"]=digest(path)
        serial["live_calls_delta"]=delta("serialPlaybackCalls")
        serial["live_late_calls_delta"]=delta("serialPlaybackDeadlineMisses")
        counters["serial_tracks"]=serial
        counters["track_deadline_misses"]=serial["deadline_misses"]
    tags=re.findall(r"C6_TAG (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)",(root/"c6.log").read_text())
    quality=set()
    held=[0,0]
    modes=set()
    sizes=[]
    independent=0
    for i in range(result["saves"]):
        captures=[]
        for k,state in enumerate(json.loads((root/"states"/f"{i}.json").read_text())["data"]):
            body=ElementTree.fromstring(juce_bytes(state)[8:].rstrip(b"\0"))
            data=juce_bytes(body.findtext("IComponent"))
            if data[:4]!=b"CMLS" or zlib.crc32(data[16:])!=struct.unpack_from("<I",data,12)[0]:
                raise ValueError("Bad component save")
            modes.add(data[18])
            quality.add(data[19])
            held[k]+=data[20]
            if data[20]:
                sizes.append(len(data))
                captures.append(data[146:])
        independent+=len(captures)==2 and captures[0]!=captures[1]
    continuous=False
    if len(tags)==1:
        first,last,frames,errors,wrong,gaps,begin,length=map(int,tags[0])
        # Check the entire measured window, excluding the DAW's transport
        # start fade. A discontinuity inside it breaks the consecutive run.
        start=round(result["start"]["transportPosition"]*96000)
        end=round(result["end"]["transportPosition"]*96000)
        continuous=(wrong==0 and begin<=start and begin+length>=end and
                    end-start>=seconds*96000 and samples[-1]["elapsed"]>=seconds)
    blockers=[]
    identity=json.loads((root/"identity.json").read_text())
    candidate=identity.get("release_candidate")
    if candidate:
        if (identity["host"]!=candidate or identity["diagnostic_host"] or identity["copy_control"]
            or "windows" in result or path.exists() or "stopped" not in result):
            raise ValueError("Release candidate identity or collection mode changed")
        blockers.append("Separate Release candidate run")
    elif identity["host"]!=HOST_HASH or identity.get("diagnostic_host"):
        blockers.append("Separate host")
    elif (identity.get("bundle")!=BUNDLE_HASH or not health or path.exists()
          or "windows" in result or identity.get("copy_control")):
        blockers.append("Missing designated Release identity or compact playback evidence")
    timing=callback_diagnostics(observations)
    if timing:
        counters["callback_diagnostics"]=timing
        if timing["deadline_misses"] or timing["arrival_gaps"]:
            blockers.append("Device callback deadline or arrival fault")
    if "arrivalEvents" in result["start"] or "arrivalEvents" in result["end"]:
        trace=fault_trace(result["start"],result["end"])
        counters["fault_trace"]=trace
        if any(trace["tracks"][f["trackId"]]["tail_resets"] for f in tracks
               if f["trackId"]!=TRACK_IDS[2]):
            blockers.append("Unexpected infinite-tail reset")
    if identity.get("copy_control"):
        counters["copy_control"]=read_control(root,result["windows"])
        blockers.append("Synthetic monitor saves enabled")
    elif identity.get("diagnostic_host"):
        log=(root/"c6.log").read_text()
        if "C6_STATE_NS " in log:
            counters["state_timing"]=save_breakdown(log,sizes)
    if "windows" in result:
        counters["busy_windows"]=busy_windows(result["start"],result["windows"],result["end"])
        blockers.append("Diagnostic snapshots enabled")
    if not continuous:
        blockers.append("No uninterrupted tagged run covering the measurement")
    if not counters["clean_counters"] or any(skips.values()) or counters["track_deadline_misses"]:
        blockers.append("Device or host fault counters")
    if health:
        if ("windows" in result or result["stopped"]["transportPlaying"] or path.exists()
                or any(identity["policy"][k] is not False for k in
                       ("callbackDiagnostics","araDiagnostics","hangMonitoring"))):
            raise ValueError("Invalid Release telemetry policy")
        report=release_health(health,TRACK_IDS,result["start"]["lastCallbackCounter"],
                              result["end"]["lastCallbackCounter"])
        counters["release_health"]=report
        counters["diagnostic_timing_available"]=counters["timing_available"]
        counters["timing_available"]=True
        # All serial work finished before callback exit. A late callback
        # cannot by itself identify which track, if any, ran late.
        if report["passed"]:
            counters["track_deadline_misses"]=0
        if not report["passed"] or counters["parallel_batches"]:
            blockers.append("Release coverage, deadline or budget fault")
    elif not counters["timing_available"]:
        blockers.append("Device callback timing unavailable")
    if counters["parallel_deadline_misses"]:
        blockers.append("Parallel track deadline fault")
    if not tracks:
        blockers.append("Track skips unavailable")
    if not health:
        if "serial_tracks" not in counters:
            blockers.append("No measured track execution deadlines")
        elif not serial["passed"] or serial["live_late_calls_delta"]:
            blockers.append("Serial track deadline or budget fault")
    if seconds!=1800 or counters["callbacks"]<2700000 or counters["max_poll_gap_seconds"]>10:
        blockers.append("Incomplete 30-minute observation")
    if ([f["name"] for f in result["fx"]]!=["Cumulus","Cumulus","C6Tag"]
        or result["plugins"][0]["fileOrIdentifier"]!=str(PLUGIN)
        or any(f["pluginPath"]!=result["plugins"][0]["identifier"] for f in result["fx"][:2])):
        blockers.append("Unverified native inserts")
    if (len(tracks)!=3 or any(t["trackFXCount"]!=1 for t in tracks) or
        result["churn"]!=360 or result["stalls"]!=90 or result["qualities"]!=90 or
        result["saves"]!=360 or independent!=result["saves"] or len(modes)!=4 or len(quality)!=4):
        blockers.append("Incomplete native workload")
    summary=dict(seconds=seconds,host=identity["host"],bundle=identity.get("bundle"),
                 tags=tags,continuous=continuous,telemetry=counters,
                 independent_held_pairs=independent,blockers=blockers,
                 modes=sorted(modes),qualities=sorted(quality),held_saves=held,
                 samples=len(samples),elapsed=samples[-1]["elapsed"],restored=True,
                 timing_status="release_aggregate" if health else "observed" if timing else result["end"].get("audioCallbackTimingStatus"),
                 candidate_stress_passed=bool(candidate and health and len(blockers)==1),
                 qualified=not blockers)
    (root/"native.json").write_text(json.dumps(summary,indent=2))
    print(summary)
    return summary

def run(root,seconds,diagnose=False,diagnostic_host=False,control=False,speakers=False,release_sha256=None):
    daw=DAW
    if not diagnostic_host and not release_sha256:
        verify_host()
        if diagnose or control:
            raise ValueError("Use --diagnostic-host for snapshots or copy controls")
    if release_sha256:
        if diagnostic_host or diagnose or control:
            raise ValueError("Release requires compact telemetry only")
        daw=ROOT/"build/openstudio-release/OpenStudio_artefacts/Release/OpenStudio.app/Contents/MacOS/OpenStudio"
    if diagnostic_host:
        daw=ROOT/"build/openstudio-diagnostic/OpenStudio_artefacts/Release/OpenStudio.app/Contents/MacOS/OpenStudio"
    policy=json.loads((daw.parents[1]/"Resources/OpenStudio.build-policy.json").read_text())
    if policy["callbackDiagnostics"]!=diagnostic_host:
        raise ValueError("Unexpected host callback policy")
    host_hash=digest(daw)
    if release_sha256 and host_hash!=release_sha256:
        raise ValueError("Release candidate changed")
    alternate=(daw,host_hash) if diagnostic_host or release_sha256 else None
    root.mkdir(parents=True)
    for sub in ("states","samples","profile"):
        (root/sub).mkdir()
    if control:
        (root/"copies").mkdir()
        diagnose=True
    if not alternate and host_hash!=HOST_HASH:
        raise ValueError("Host changed")
    identity=dict(host=host_hash,policy=policy,release_candidate=release_sha256,diagnostic_host=diagnostic_host,
                  bundle=None if alternate else BUNDLE_HASH,
                  copy_control=control,plugin=digest(BINARY),monitor=digest(TAG/"Contents/MacOS/C6Tag"))
    (root/"identity.json").write_text(json.dumps(identity))
    home=str(root/"profile")
    for plugin,name in ((TAG,"tag"),(PLUGIN,"candidate")):
        with (root/(name+".log")).open("w") as log:
            subprocess.run([daw,"--plugin-scan-probe-headless",plugin,"--plugin-format","VST3",
                            "--report",root/(name+".xml")],env=dict(os.environ,HOME=home,CFFIXED_USER_HOME=home),
                           stdout=log,stderr=subprocess.STDOUT,check=True,timeout=60)
    if speakers:
        initial=seed_speakers(root)
    material(root,seconds)
    tracks=[]
    for i,key in enumerate(TRACK_IDS):
        clip=dict(id="input"+str(i),name="PHT" if i<2 else "counter",filePath=str(root/f"{i}.wav"),
                  startTime=0,duration=seconds+4,offset=0,volumeDB=0,sampleRate=96000 if i==2 else 32000,
                  sourceLength=seconds+4)
        tracks.append(dict(id=key,name=f"C6 {i}",type="audio",volumeDB=-60,pan=0,muted=False,
                           inputType="stereo",trackChannelCount=2,masterSendEnabled=True,
                           trackFXPaths=[],trackFXTypes=[],trackFXStates=[],inputFXPaths=[],
                           midiClips=[],sends=[],clips=[clip]))
    project=dict(version="1.2.0",projectName="C6",projectSampleRate=96000,tempo=120,
                 timeSignature=dict(numerator=4,denominator=4),tracks=tracks,masterFXPaths=[],
                 masterFXStates=[],markers=[],regions=[],masterVolume=1)
    (root/"CumulusProbe.osproj").write_text(json.dumps(project))
    try:
        launch(root,"c6",PLUGIN,root/"candidate.xml",diagnostic_host=alternate,
               stress=dict(seconds=seconds,diagnose=diagnose,serialTrace=diagnostic_host,copyControl=control,
                           expectedOutput=initial["outputDevice"] if speakers else None,
                           presets=[preset(i) for i in range(4)]))
    finally:
        if (root/"c6.json").exists():
            data=json.loads((root/"c6.json").read_text())
            if data.get("after")!=data["before"]:
                (root/"c6probe.json").write_text(json.dumps(data))
                restored=launch(root,"c6restore",PLUGIN,root/"candidate.xml",diagnostic_host=alternate)
                if restored["after"]!=data["before"]:
                    raise RuntimeError("Device settings not restored")
    if speakers:
        final=speaker_settings()
        (root/"speaker-after.json").write_text(json.dumps(final))
        if final!=initial or any(data["before"][k]!=v for k,v in initial.items()):
            raise RuntimeError("Speaker settings differed from the original Core Audio configuration")
    if (digest(BINARY)!=identity["plugin"] or digest(daw)!=host_hash or
        digest(TAG/"Contents/MacOS/C6Tag")!=identity["monitor"]):
        raise ValueError("Changed C6 binary")
    if not alternate:
        verify_host()
    summary=inspect(root,seconds)
    if seconds==1800 and not summary["qualified"]:
        raise SystemExit("Native qualification blocked: review timing, dropout and continuity evidence. See native.json")

if __name__=="__main__":
    import argparse
    parser=argparse.ArgumentParser()
    parser.add_argument("root",type=Path)
    parser.add_argument("seconds",type=int)
    parser.add_argument("--diagnose",action="store_true")
    parser.add_argument("--diagnostic-host",action="store_true")
    parser.add_argument("--copy-control",action="store_true")
    parser.add_argument("--studio-speakers",action="store_true")
    parser.add_argument("--release-sha256",help="Pinned local OpenStudio Release candidate")
    args=parser.parse_args()
    run(args.root.resolve(),args.seconds,args.diagnose,args.diagnostic_host,args.copy_control,args.studio_speakers,args.release_sha256)
