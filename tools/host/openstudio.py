"""Run the designated Mac host in a private profile. Separate offline observations
from the live project gate. Do not infer device or queue delivery from scan labels.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
from xml.etree import ElementTree

ROOT=Path(__file__).resolve().parents[2]
HOST_HASH="7ca41ac48052f714eeaa4c2462b36d90ee7f191dec026c8dc5f1143e71957d1d"
BUNDLE_HASH="d0b7065f9280a0d5bea5661655abe0c25a41ba9403e31cdb6f3ac58c368f4d9b"
DAW=ROOT/".cache/hosts"/HOST_HASH/"OpenStudio.app/Contents/MacOS/OpenStudio"
PLUGIN=ROOT/"build/scan/Cumulus.vst3"
BINARY=PLUGIN/"Contents/MacOS/Cumulus"
REQUIRED=("stereo","insertion","delivered_queues","echo","bypass","suspension_observed",
          "saved","reopened","export","restored_settings")


def check_probe(observations,identity):
    if not identity or observations.get("candidate")!=identity:
        raise ValueError("Wrong candidate")
    if (observations.get("device_rate"),observations.get("block")) not in ((48000,128),(44100,256)):
        raise ValueError("Unverified device settings")
    missing=[key for key in REQUIRED if observations.get(key) is not True]
    if missing:
        raise ValueError("Missing host observations "+", ".join(missing))


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream,"sha256").hexdigest()


def scan_result(root):
    report=ElementTree.parse(root/"scan.xml").getroot()
    plugin=report.find("PLUGIN")
    qualification=report.find("QUALIFICATION")
    if (report.get("status")!="ok" or report.get("pluginCount")!="1" or plugin is None
        or plugin.get("name")!="Cumulus" or plugin.get("file")!=str(PLUGIN)
        or plugin.get("format")!="VST3" or qualification is None or qualification.get("success")!="1"):
        raise ValueError("Missing or wrong OpenStudio candidate")
    checks={item.get("id"):item for item in qualification.findall("CHECK")}
    expected={"save_state","editor_create_0","editor_visible_0","editor_create_1","editor_visible_1"}
    for rate in (44100,48000,96000):
        for size in (128,512):
            prefix=f"{rate}_{size}_"
            expected.update(prefix+k for k in ("instantiate","attach_fx","process","host_fault"))
            if (rate,size)!=(44100,128):
                expected.add(prefix+"state_recall")
    if not expected<=checks.keys() or any(c.get("status")!="pass" for c in checks.values()):
        raise ValueError("Incomplete scan or failed native checks")
    if any(checks[f"editor_create_{i}"].get("detail")!="native editor" for i in range(2)):
        raise ValueError("Generic editor substituted")
    log=(root/"scan.log").read_text()
    routing=re.findall(r"\(Cumulus\) prepared at (\d+)Hz / (\d+) samples inCh=2 outCh=2",log)
    if not routing:
        raise ValueError("No stereo preparation evidence")
    return dict(scan_checks=len(checks),prepared=routing,state=checks["save_state"].get("detail"))


def bundle_digest(app):
    result=hashlib.sha256()
    for entry in sorted(app.rglob("*")):
        if entry.is_symlink():
            raise ValueError("Unexpected OpenStudio symlink")
        if entry.is_file():
            result.update(entry.relative_to(app).as_posix().encode()+b"\0")
            result.update(bytes.fromhex(digest(entry)))
    return result.hexdigest()


def verify_host():
    if not DAW.is_file() or digest(DAW)!=HOST_HASH or bundle_digest(DAW.parents[2])!=BUNDLE_HASH:
        raise ValueError(f"Missing or changed designated OpenStudio Release at {DAW}")


def run(root):
    home=root/"home"
    home.mkdir()
    export=root/"export"
    export.mkdir()
    env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home),
             PATH=str(ROOT/".cache/media")+os.pathsep+os.environ["PATH"])
    verify_host()
    identity=digest(BINARY)
    results=dict(candidate=identity,daw=HOST_HASH,bundle=BUNDLE_HASH,profile=str(home))
    with (root/"scan-console.log").open("w") as f:
        subprocess.run([DAW,"--plugin-scan-probe-headless",PLUGIN,"--plugin-format","VST3",
                        "--plugin-qualify","--plugin-editor-check","--report",root/"scan.xml"],
                       env=env,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=60)
    results.update(scan_result(root))
    media=shutil.which("ffmpeg",path=env["PATH"])
    results["ffmpeg"]=digest(Path(media)) if media else None
    env["OPENSTUDIO_FX_REGRESSION_PLUGIN"]=str(PLUGIN)
    with (root/"export.log").open("w") as f:
        proc=subprocess.run([DAW,"--render-export-regression-headless","--report",
                             export/"result.json","--output-dir",export],
                            env=env,stdout=f,stderr=subprocess.STDOUT,timeout=180)
    report=json.loads((export/"result.json").read_text())
    checks=report["checks"]
    external={c["id"]:c["status"] for c in checks if c["id"].startswith("external_")}
    results.update(external=external,export_exit=proc.returncode,
                   failed=[c["id"] for c in checks if c["status"]=="fail"],
                   hardware=report["hardwareAfter"])
    params=json.loads((export/"external-track-parameters.json").read_text())
    results["parameter_ids"]=[p["hostParamId"] for p in params]
    if digest(BINARY)!=identity or digest(DAW)!=HOST_HASH:
        raise ValueError("Executable changed during test")
    (root/"observations.json").write_text(json.dumps(results,indent=2))
    if not {"external_fx_catalog_identity","external_track_fx_changed_knob_round_trip",
            "external_track_fx_state_round_trip"}<=external.keys() or set(external.values())!={"pass"}:
        raise ValueError("External FX checks missing or failed")
    if results["parameter_ids"]!=list(map(str,range(100,120))):
        raise ValueError("Unexpected parameter identities")
    if proc.returncode or results["failed"]:
        raise ValueError(f'OpenStudio export suite failed {len(results["failed"])} checks')
    return results


def trace_summary(rows):
    blocks,points=[],[]
    echo=False
    for row in rows:
        fields=row.split()
        if not fields or row in ("CMLS_BEGIN","CMLS_END"):
            continue
        if fields[0]=="P":
            _,index,usec,size,bypass=fields
            if int(index)!=len(blocks) or int(size)<0:
                raise ValueError("Invalid block sequence")
            blocks.append((int(usec),int(size),int(bypass)))
        elif fields[0]=="Q":
            _,block,index,pid,offset,value=fields
            if not 0<=float(value)<=1 or int(index)!=len(points):
                raise ValueError("Invalid queue trace")
            points.append((int(block),int(pid),int(offset),float(value)))
        elif fields[0]=="E":
            echo=int(fields[1])>0
        else:
            raise ValueError("Unknown record or overflow")
    if not blocks or any(not 0<=b<len(blocks) or not 0<=offset<max(1,blocks[b][1])
                         for b,_,offset,_ in points):
        raise ValueError("Invalid trace extent")
    gaps=[b[0]-a[0] for a,b in zip(blocks,blocks[1:])]
    if min(gaps,default=0)<0:
        raise ValueError("Non-monotonic trace")
    return dict(frames=sum(b[1] for b in blocks),calls=len(blocks),echo=echo,
                block_sizes=sorted({b[1] for b in blocks}),max_gap_us=max(gaps,default=0),
                delivered_queues={100,112}<={p[1] for p in points},points=points,
                bypass_calls=sum(b[2] for b in blocks))


def juce_bytes(encoded):
    # JUCE MemoryBlock stores the least significant six bits first.
    count,text=encoded.split(".",1)
    if not 0<int(count)<=524288 or len(text)!=(int(count)*8+5)//6:
        raise ValueError("Invalid host envelope length")
    alphabet=".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"
    data=bytearray()
    bits=used=0
    for char in text:
        bits|=alphabet.index(char)<<used
        used+=6
        if used>=8:
            data.append(bits&255)
            bits>>=8
            used-=8
    if bits:
        raise ValueError("Nonzero padding")
    return bytes(data)


def verify_live(root):
    """Check saved T018 probe artifacts only. Never substitute these for a fresh host run."""
    import struct
    import wave
    import zlib
    home=root/"home"
    track=json.loads((home/"CumulusProbe.osproj").read_text())["tracks"][0]
    if len(track["trackFXPaths"])!=1 or not track["trackFXPaths"][0].startswith("VST3-Cumulus-"):
        raise ValueError("Wrong track effect")
    raw=juce_bytes(track["trackFXStates"][0])
    state=ElementTree.fromstring(raw[8:].rstrip(b"\0"))
    blob=juce_bytes(state.findtext("IComponent"))
    params={int(p.get("id")):float(p.get("value")) for p in state.findall("OpenStudioHostParameters/Parameter")}
    # Component state version 4 (Sync, scatter, Tape, Feedback boost and
    # Envelope after the nine dials).
    if (len(blob)!=146 or blob[:8]!=b"CMLS\x04\0\0\0" or
        struct.unpack_from("<II",blob,8)!=(130,zlib.crc32(blob[16:])) or
        blob[16]!=params[112] or params[112]!=1 or struct.unpack_from("<d",blob,21)[0]!=params[100]
        or params[100]!=0):
        raise ValueError("Controller and saved component disagree")
    trace=(root/"session.log").read_text().splitlines()
    if trace[0]!="CMLS_BEGIN" or trace[-1]!="CMLS_END":
        raise ValueError("Partial trace")
    stats=trace_summary(trace)
    edits={pid:value for _,pid,_,value in stats["points"]}
    if (not set(range(100,113))<=set(edits)<=set(range(100,120)) or abs(edits[100]-.709)>1e-6 or edits[112]!=0
        or stats["bypass_calls"] or stats["block_sizes"]!=[256]):
        raise ValueError("Unexpected live settings")
    logs=[(root/name).read_text() for name in ("recall.log","trace-host.log")]
    for log in logs:
        if (log.rfind("accepted: rate=44100 buffer=16 success=true")<=
            log.rfind("accepted: rate=44100 buffer=256 success=true") or
            "accepted: rate=44100 buffer=256 success=true" not in log):
            raise ValueError("Device was not restored")
    outputs={}
    for name in ("CumulusActive","CumulusHostBypass"):
        route=json.loads((home/(name+"_render_route_report.json")).read_text())
        if (route["normalize"] or route["trimmedStartupLatencySamples"]!=176 or
            route["tracks"][0]["trackFxCount"]!=1 or route["tracks"][0]["id"]!=track["id"]):
            raise ValueError("Unexpected render route")
        with wave.open(str(home/(name+".wav"))) as wav:
            if wav.getparams()[:4]!=(2,3,44100,396900):
                raise ValueError("Unexpected export format")
            data=wav.readframes(396900)
            if len(data)!=396900*6 or not any(data):
                raise ValueError("Short or silent output")
            outputs[name]=hashlib.sha256(data).hexdigest()
    if len(set(outputs.values()))!=1:
        raise ValueError("Aligned dry outputs differ")
    def binary(name):
        return digest(root/(name+".vst3")/"Contents/MacOS/Cumulus")
    evidence=dict(candidate=binary("initial"),diagnostic=binary("diagnostic"),device_rate=44100,
        block=256,stereo=all("Cumulus (inCh=2 outCh=2)" in log for log in logs),
        insertion=True,saved=True,reopened=logs[0].count("Successfully loaded: Cumulus")>=2,
        restored_settings=True,bypass=True,export=True,pcm=outputs,
        suspension_observed=stats["max_gap_us"]>5000000 and all(
            phrase+" track FX 0 on track "+track["id"] in logs[1] for phrase in ("Bypassed","Unbypassed")),
        **stats)
    identities=json.loads((root/"identity.json").read_text())
    check_probe(evidence,identities["candidate"])
    if evidence["diagnostic"]!=identities["diagnostic"]:
        raise ValueError("Wrong trace build")
    return evidence



def live_trace(rows):
    if not rows or rows[0]!="CMLS_BEGIN" or rows[-1]!="CMLS_END":
        raise ValueError("Incomplete live trace")
    stats=trace_summary(rows)
    blocks=[list(map(int,r.split()[1:])) for r in rows if r.startswith("P ")]
    edits=[(pid,value) for _,pid,_,value in stats["points"]]
    gap=max(range(1,len(blocks)),key=lambda i:blocks[i][1]-blocks[i-1][1],default=0)
    if (not stats["echo"] or stats["block_sizes"]!=[256]
        or (100,.625) not in edits or (112,1) not in edits or (112,0) not in edits
        or stats["max_gap_us"]<500000 or not 20<=gap<=len(blocks)-20
        or sum(b[3] for b in blocks[:gap])<20 or any(b[3] for b in blocks[gap-10:])):
        raise ValueError("Missing live bypass, echo, suspension or recovery")
    stats["suspension_observed"]=True
    return stats


def speaker_settings():
    # Read the device directly, since it need not be the system default.
    probe=ROOT/"build/c6_output"
    rate,frames=map(int,subprocess.check_output([probe],text=True,timeout=10).split())
    return dict(outputDevice="Mac Studio Speakers",sampleRate=rate,bufferSize=frames)


def seed_speakers(root):
    initial=speaker_settings()
    settings=root/"profile/Library/OpenStudio/audio_device_settings.xml"
    settings.parent.mkdir(parents=True,exist_ok=True)
    config=ElementTree.Element("DEVICESETUP",deviceType="CoreAudio",
        audioOutputDeviceName=initial["outputDevice"],audioInputDeviceName="",
        audioDeviceRate=str(initial["sampleRate"]),audioDeviceBufferSize=str(initial["bufferSize"]),
        audioDeviceInChans="0",audioDeviceOutChans="11")
    ElementTree.ElementTree(config).write(settings)
    (root/"speaker-before.json").write_text(json.dumps(initial))
    return initial


def launch(root, phase, plugin, scan, other=None, *, stress=None, diagnostic_host=None):
    daw,expected=diagnostic_host or (DAW,HOST_HASH)
    if not diagnostic_host:
        verify_host()
    if diagnostic_host and phase not in ("c6","c6restore"):
        raise ValueError("Diagnostic host outside C6")
    import wave
    import math
    from array import array
    initial=None
    if not phase.startswith("c6") and os.environ.get("CUMULUS_STUDIO_SPEAKERS")=="1":
        initial=seed_speakers(root)
    home=root/"profile"
    catalog=home/"Library/Application Support/OpenStudio/Plugins"
    catalog.mkdir(parents=True,exist_ok=True)
    entry=ElementTree.parse(scan).getroot().find("PLUGIN")
    entry.set("file",str(plugin))
    plugins=ElementTree.Element("KNOWNPLUGINS")
    plugins.append(entry)
    if phase=="c6":
        plugins.append(ElementTree.parse(root/"tag.xml").getroot().find("PLUGIN"))
    ElementTree.ElementTree(plugins).write(catalog/"PluginList.xml")
    app=root/"OpenStudio.app"
    web=app/"Contents/Resources/webui"
    audio=root/"input.wav"
    if not app.exists():
        shutil.copytree(daw.parents[2],app,symlinks=True)
        if not diagnostic_host and bundle_digest(app)!=BUNDLE_HASH:
            raise ValueError("OpenStudio copy changed before driver injection")
        index=web/"index.html"
        index.write_text(index.read_text().replace("</body>",'<script type="module" src="./assets/CumulusProbe.js"></script></body>'))
        with wave.open(str(audio),"wb") as wav:
            wav.setparams((2,2,44100,0,"NONE",""))
            wav.writeframes(array("h",(round(400*math.sin(math.tau*f*n/44100))
                                       for n in range(44100*8) for f in (220,330))).tobytes())
    if phase=="history":
        sys.path.insert(0,str(ROOT/"tests/fixtures"))
        from generate import material, PEAK
        hits=[frame[0] for frame in material()]
        with wave.open(str(audio),"wb") as wav:
            wav.setparams((2,2,44100,0,"NONE",""))
            wav.writeframes(array("h",(round(PEAK*v*.2) for n in range(8*44100)
                                      for v in hits[n*32000//44100])).tobytes())
    if phase in ("journey","voices"):
        if phase=="journey":
            shutil.copyfile(audio,root/"probe-tone.wav")
        with wave.open(str(ROOT/"tests/fixtures/phrase.wav")) as src:
            phrase=array("h",src.readframes(src.getnframes()))
        with wave.open(str(audio),"wb") as wav:
            wav.setparams((2,2,44100,0,"NONE",""))
            wav.writeframes(array("h",(phrase[n*32000//44100]//5
                                       for n in range(8*44100) for _ in (0,1))).tobytes())
    exe=app/"Contents/MacOS/OpenStudio"
    if digest(exe)!=expected:
        raise ValueError("Unexpected host")
    cfg=dict(folder=str(root),phase=phase,audio=str(audio),id="6ef8bc9d-70ff-41bf-b850-87da9d677f3a")
    js=Path(__file__).with_name("OpenStudioProbe.js").read_text()
    if phase=="c6":
        cfg.update(stress)
        js=Path(__file__).with_name("C6Journey.js").read_text()+"\n"+js
    if phase=="c6restore":
        original=json.loads((root/"c6probe.json").read_text())["before"]
        js="const originalDevice="+json.dumps(original)+";\n"+js
    if other:
        cfg.update(other=other)
        js=Path(__file__).with_name("ProjectJourney.js").read_text()+"\n"+js
        if phase=="insert":
            sys.path.insert(0,str(ROOT/"tests/fixtures"))
            from generate import material, PEAK
            # D2 starts on silence. D3 follows with P, H and T and one second of tail.
            frames=list(material())
            pcm=array("h",[0])*(8*44100*2)
            for n in range(44100,6*44100):
                source=frames[(n-44100)*32000//44100]
                for c in (0,1):
                    pcm[2*n+c]=round(PEAK*sum(pair[c] for pair in source)/3)
            with wave.open(str(root/"material.wav"),"wb") as wav:
                wav.setparams((2,2,44100,0,"NONE",""))
                wav.writeframes(pcm.tobytes())
            with wave.open(str(root/"silence.wav"),"wb") as wav:
                wav.setparams((2,2,44100,0,"NONE",""))
                wav.writeframes(bytes(8*44100*4))
            with wave.open(str(root/"second.wav"),"wb") as wav:
                wav.setparams((2,2,44100,0,"NONE",""))
                wav.writeframes(array("h",(round(460*math.sin(math.tau*f*n/44100))
                              for n in range(44100*8) for f in (660,880))).tobytes())
    (web/"assets/CumulusProbe.js").write_text(js+"\nprobe("+json.dumps(cfg)+");")
    args=[exe] if phase in ("insert","c6probe","c6restore") else [exe,root/"CumulusProbe.osproj"]
    if phase in ("held","print","candidate"): args=[exe,root/"Held.osproj"]
    extra={"CUMULUS_TRACE_AUDIO":str(root/"journey.f32")} if phase=="journey" else {}
    if phase=="c6" and stress.get("copyControl"):
        extra["CUMULUS_C6_COPY"]="1"
    if phase=="history":
        extra=dict(CUMULUS_HISTORY_PILOT=str(root),CUMULUS_TRACE_AUDIO=str(root/"history.f32"))
    if phase in ("held","print"):
        extra=dict(CUMULUS_TRACE_AUDIO=str(root/phase),CUMULUS_PER_INSTANCE="1")
    if phase in ("voices","record"):
        if (root/"action.json").exists(): (root/"action.json").rename(root/"history-action.json")
        extra=dict(CUMULUS_HISTORY_PILOT=str(root))
    with (root/(phase+".log")).open("w") as log:
        env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home),**extra)
        env.pop("OPENSTUDIO_SERIAL_TRACK_TRACE",None)
        if phase=="c6":
            if diagnostic_host and stress.get("serialTrace"):
                env["OPENSTUDIO_SERIAL_TRACK_TRACE"]=str(root/"serial-tracks.bin")
            if not stress.get("copyControl"):
                env.pop("CUMULUS_C6_COPY",None)
            import time
            start=last=time.monotonic()
            with subprocess.Popen(args,env=env,stdout=log,stderr=subprocess.STDOUT) as proc:
                try:
                    serial=0
                    while proc.poll() is None:
                        time.sleep(1)
                        while (root/"samples"/f"{serial}.json").exists():
                            serial+=1
                            last=time.monotonic()
                        if time.monotonic()-last>(10 if serial else 90) or time.monotonic()-start>stress["seconds"]+120:
                            raise TimeoutError("OpenStudio C6 heartbeat stopped")
                    if proc.returncode:
                        raise RuntimeError(f"OpenStudio exit {proc.returncode}")
                finally:
                    if proc.poll() is None:
                        proc.kill()
        else:
            subprocess.run(args,env=env,stdout=log,stderr=subprocess.STDOUT,
                           timeout=90 if phase=="voices" else 40,check=True)
    (home/"Library/OpenStudio/logs/OpenStudio_Startup.log").rename(root/(phase+"-host.log"))
    result=json.loads((root/(phase+".json")).read_text())
    if initial:
        final=speaker_settings()
        (root/"speaker-after.json").write_text(json.dumps(final))
        if (final!=initial or any(result["before"][k]!=v for k,v in initial.items())
            or result.get("device",{}).get("outputDevice")!=initial["outputDevice"]):
            raise RuntimeError("Unexpected speaker setup or failed restoration during "+phase)
    return result



def verify_session(root,phase,plugin,result):
    if result.get("done") is not True or result["phase"]!=phase:
        raise ValueError(f"{phase}: {result.get('error','incomplete')}")
    device=result["device"]
    if (device["sampleRate"]!=44100 or device["bufferSize"]!=256
        or device["numActiveOutputChannels"]!=2 or not device["audioDeviceRunning"]):
        raise ValueError("Unexpected device or routing")
    for key in ("audioDeviceType","outputDevice","inputDevice","sampleRate","bufferSize",
                "activeInputChannelIndices","activeOutputChannelIndices"):
        if result["before"][key]!=result["after"][key]:
            raise ValueError("Device setting not restored: "+key)
    p,=result["plugins"]
    fx,=result["fx"]
    if (p["fileOrIdentifier"]!=str(plugin) or fx["pluginPath"]!=p["identifier"]
        or fx["name"]!="Cumulus" or fx["bypassed"] or fx["runtimeFault"]):
        raise ValueError("Wrong live plug-in")
    params=result["params"]
    if [int(v["hostParamId"]) for v in params]!=list(range(100,120)):
        raise ValueError("Wrong host parameters")
    if phase not in ("insert","held","print","candidate") and (params[0]["value"]!=.625 or params[12]["value"]!=1):
        raise ValueError("Wrong reopened values")
    log=(root/(phase+"-host.log")).read_text()
    if ("Successfully loaded: Cumulus (inCh=2 outCh=2)" not in log
        or "Exact catalog identifier found" not in log):
        raise ValueError("Missing native insertion evidence")


def compare_audio(actual, expected):
    import math
    if not actual or len(actual)!=len(expected):
        raise ValueError("Incomplete replay")
    peak=0.
    for a,b in zip(actual,expected):
        if not math.isfinite(a-b):
            raise ValueError("Non-finite native audio")
        peak=max(peak,abs(a-b))
    if peak>1/32768:
        raise ValueError(f"Different native replay, peak error {peak}")
    return dict(max_error=peak,frames=len(actual)//2)


def replay(root,name,inputs,events):
    from array import array
    prefix=root/name
    prefix.with_suffix(".input").write_bytes(inputs.tobytes())
    prefix.with_suffix(".events").write_text(events)
    subprocess.run([ROOT/"build/module_host",PLUGIN,prefix,"replay"],check=True,timeout=30)
    return array("f",prefix.with_suffix(".expected").read_bytes())


def compare_export(root,pcm,data):
    from array import array
    import math
    samples=array("f",(v/32768 for v in array("h",pcm)))
    samples.extend([0.]*(2*(44100+176)))
    blocks,last=divmod(len(samples)//2,512)
    reference=replay(root,"active",samples,"512 100 0 0.625\n"+"512\n"*(blocks-1)+str(last)+"\n")[352:]
    actual=array("f",(int.from_bytes(data[i:i+3],"little",signed=True)/8388608
                      for i in range(0,len(data),3)))
    if len(actual)!=len(reference) or len(actual)!=396900*2:
        raise ValueError("Truncated export")
    # The host snapshots a running effect. Compare levels against a fresh
    # instance, including a separate tail. Live parity uses exact input replay.
    levels=[]
    for c in (0,1):
        for start,end in ((0,8),(8,9)):
            span=slice(start*88200+c,end*88200,2)
            a,b=[sum(v*v for v in buf[span]) for buf in (actual,reference)]
            if min(a,b)<=0 or not abs(10*math.log10(a/b))<=1:
                raise ValueError(f"Export level mismatch on channel {c} at {start}s")
            levels.append(10*math.log10(a/b))
    (root/"export-levels.json").write_text(json.dumps(levels))


def journey_trace(rows):
    if not rows or rows[0]!="CMLS_BEGIN" or rows[-1]!="CMLS_END":
        raise ValueError("Incomplete native journey")
    stats=trace_summary(rows)
    edits=[(pid,value) for _,pid,_,value in stats["points"]]
    required=[(112,0),(100,.2),(105,1),(109,1),(100,.72),(101,.65),(102,.625),
              (103,.5),(110,1),(110,0),(109,0),(103,.2),(104,.86),(106,.9),
              (107,.45),(108,.5),(112,1),(112,0),(105,.35)]
    if (not stats["echo"] or stats["block_sizes"]!=[256] or stats["frames"]<6*44100 or
        any(not any(pid==i and abs(value-v)<1e-5 for pid,value in edits) for i,v in required)):
        raise ValueError(f"Missing granular edits or routing {edits[:40]}")
    return stats


def verify_journey(root):
    from array import array
    rows=(root/"journey.log").read_text().splitlines()
    stats=journey_trace(rows)
    raw=array("f",(root/"journey.f32").read_bytes())
    if len(raw)!=4*stats["frames"]:
        raise ValueError("Native recording extent differs")
    source,actual=array("f"),array("f")
    for channel in (0,2):
        buf=array("f",[0.])*(2*stats["frames"])
        buf[::2],buf[1::2]=raw[channel::4],raw[channel+1::4]
        if channel==0:
            source=buf
        else:
            actual=buf
    points={}
    for block,pid,offset,value in stats["points"]:
        points.setdefault(block,[]).append(f"{pid} {offset} {value}")
    controls="".join("256 "+" ".join(points.get(i,[]))+"\n" for i in range(stats["calls"]))
    expected=replay(root,"journey",source,controls)
    stats.update(compare_audio(actual,expected))
    def edge(pid,v,after=-1):
        return next(b*256+o for b,i,o,value in stats["points"]
                    if i==pid and abs(value-v)<1e-5 and b*256+o>after)
    held=edge(109,1)
    release=edge(109,0,held)
    bypass=edge(112,1,release)
    resume=edge(112,0,bypass)
    if resume-bypass<4000 or len(source)//2-resume<22050:
        raise ValueError("Missing bypass interval or resumed tail")
    if actual[2*(bypass+176):2*(resume+176)]!=source[2*bypass:2*resume]:
        raise ValueError("Incorrect native bypass delay")
    # A marker confined to bypass must have no effect on resumed grains.
    marked=source[:]
    marked[bypass*2:resume*2]=array("f",[.35,-.35])*(resume-bypass)
    alternative=replay(root,"marker",marked,controls)
    stats["resumed"]=compare_audio(actual[(resume+176)*2:],alternative[(resume+176)*2:])
    # Replace the incoming phrase while frozen. Its replacement must not
    # reach the fully wet output before release.
    marked=source[:]
    marked[(held+1000)*2:release*2]=array("f",[0.])*(2*(release-held-1000))
    alternative=replay(root,"held",marked,controls)
    span=slice((held+2000)*2,release*2)
    stats["held"]=compare_audio(actual[span],alternative[span])
    if not any(source[span]) or not any(actual[span]) or not any(actual[2*(resume+176):]):
        raise ValueError("Missing held input, wet sound or resumed tail")
    (root/"journey-summary.json").write_text(json.dumps(stats,indent=2))
    return stats


def verify_project(root,track_id,identifier):
    import struct
    import zlib
    import wave
    track,=json.loads((root/"CumulusProbe.osproj").read_text())["tracks"]
    if track["id"]!=track_id or track["trackFXPaths"]!=[identifier]:
        raise ValueError("Wrong project track")
    state=ElementTree.fromstring(juce_bytes(track["trackFXStates"][0])[8:].rstrip(b"\0"))
    blob=juce_bytes(state.findtext("IComponent"))
    params={int(p.get("id")):float(p.get("value")) for p in state.findall("OpenStudioHostParameters/Parameter")}
    if (len(blob)!=146 or blob[:8]!=b"CMLS\x04\0\0\0" or
        struct.unpack_from("<II",blob,8)!=(130,zlib.crc32(blob[16:])) or
        blob[16]!=1 or params[112]!=1 or struct.unpack_from("<d",blob,21)[0]!=.625 or params[100]!=.625):
        raise ValueError("Saved component and host edits disagree")
    with wave.open(str(root/"input.wav")) as source:
        pcm=source.readframes(352800)
    for name in ("active","bypass"):
        route=json.loads((root/(name+"_render_route_report.json")).read_text())
        output,=route["tracks"]
        if (route["normalize"] or route["trimmedStartupLatencySamples"]!=176 or
            output["trackFxCount"]!=1 or output["id"]!=track_id or not output["masterSendEnabled"]
            or route["clips"][0]["audioFile"]!=str(root/"input.wav")):
            raise ValueError("Unexpected render route")
        with wave.open(str(root/(name+".wav"))) as wav:
            if wav.getparams()[:4]!=(2,3,44100,396900):
                raise ValueError("Unexpected export format")
            data=wav.readframes(396900)
        if name=="active":
            compare_export(root,pcm,data)
            continue
        # Bypass must match the delayed original after PCM16 to PCM24 expansion.
        end=352800*6
        if (len(data)!=396900*6 or any(data[::3]) or any(data[end:]) or
            data[1:end:3]!=pcm[::2] or data[2:end:3]!=pcm[1::2]):
            raise ValueError("Export differs from compensated input")


def native(root,identity):
    build=ROOT/"build/trace"
    with (root/"diagnostics-build.log").open("w") as log:
        for cmd in (["cmake","-S",ROOT,"-B",build,"-DCMAKE_BUILD_TYPE=Release","-DCUMULUS_NATIVE_TRACE=ON"],
                    ["cmake","--build",build,"--target","Cumulus","--parallel","12"]):
            subprocess.run(cmd,stdout=log,stderr=subprocess.STDOUT,timeout=120,check=True)
    diagnostic=build/"scan/Cumulus.vst3"
    # OpenStudio includes the absolute path in its project identifier. Keep a
    # single private scan slot across separate processes, retaining both builds.
    slot=root/"Cumulus.vst3"
    shutil.copytree(PLUGIN,slot)
    sessions={}
    for phase in ("insert","reopen","trace","journey"):
        if phase=="trace":
            slot.rename(root/"candidate.vst3")
            shutil.copytree(diagnostic,slot)
        binary=slot/"Contents/MacOS/Cumulus"
        expected=digest(diagnostic/"Contents/MacOS/Cumulus") if phase in ("trace","journey") else identity
        if digest(binary)!=expected or (phase=="trace" and expected==identity):
            raise ValueError("Incorrectly staged probe build")
        result=launch(root,phase,slot,root/"scan.xml")
        if digest(binary)!=expected or digest(BINARY)!=identity:
            raise ValueError("Candidate changed during test")
        verify_session(root,phase,slot,result)
        sessions[phase]=result
        if phase=="reopen":
            verify_project(root,sessions["insert"]["track"],result["plugins"][0]["identifier"])
    journey=verify_journey(root)
    trace=sessions["trace"]
    stats=live_trace((root/"trace.log").read_text().splitlines())
    log=(root/"trace-host.log").read_text()
    interval=trace["end"]-trace["start"]
    if (not .5<interval<1.5 or abs(interval-stats["max_gap_us"]/1e6)>.1
        or not all(action+" track FX 0 on track "+sessions["insert"]["track"] in log
                   for action in ("Bypassed","Unbypassed"))):
        raise ValueError("Track FX suspension unconfirmed")
    evidence=dict(journey=journey,candidate=identity,diagnostic=expected,device_rate=trace["device"]["sampleRate"],
                  block=trace["device"]["bufferSize"],stereo=True,insertion=True,bypass=True,
                  saved=True,reopened=True,export=True,restored_settings=True,**stats)
    check_probe(evidence,identity)
    (root/"live.json").write_text(json.dumps(evidence,indent=2))
    return evidence,trace["device"]


def compare_lanes(before,after):
    def points(lanes):
        output={}
        for lane in lanes:
            name=lane["param"]
            if name in output or lane["mode"]!="read" or not lane["readEnabled"]:
                raise ValueError("Missing or inactive automation")
            output[name]=[(p["time"],p["value"]) for p in lane["points"]]
            if len(output[name])<4:
                raise ValueError("Missing points")
        if set(output)!={"plugin_track_0_0","plugin_track_0_2"}:
            raise ValueError("Expected Position and Pitch")
        return output
    if points(before)!=points(after):
        raise ValueError("Lane times or values changed during recall")
    return points(before)


def history_state(root,name):
    import struct
    import zlib
    raw=juce_bytes(json.loads((root/(name+".json")).read_text())["data"])
    xml=ElementTree.fromstring(raw[8:].rstrip(b"\0"))
    blob=juce_bytes(xml.findtext("IComponent"))
    if blob[:8]!=b"CMLS\4\0\0\0" or struct.unpack_from("<II",blob,8)!=(len(blob)-16,zlib.crc32(blob[16:])):
        raise ValueError("Malformed native state")
    params={int(p.get("id")):float(p.get("value")) for p in xml.findall("OpenStudioHostParameters/Parameter")}
    for index,value in enumerate(struct.unpack_from("<9d",blob,21)):
        if abs(value-params[index+100])>1e-6:
            raise ValueError("Controller and processor disagree on recall")
    return blob


def verify_history(root):
    import struct
    from array import array
    from math import cos,sin,tau
    result=json.loads((root/"history.json").read_text())
    lanes=compare_lanes(result["beforeLanes"],result["afterLanes"])
    saved=history_state(root,"marked")
    # State v4: each sound is 128 bytes before its capture.
    if (len(saved)!=261864 or saved[17]!=1 or saved[18:130941]!=saved[130941:] or
        any(history_state(root,label)!=saved for label in ("recalled0","recalled1","canceled"))):
        raise ValueError("Held audio or settings changed")
    reset=history_state(root,"reset")
    if reset[20] or reset[146:]!=saved[130941:] or reset[17]!=1:
        raise ValueError("Reset lost the mark")
    rows=(root/"history.log").read_text().splitlines()
    trace=trace_summary(rows[rows.index("CMLS_BEGIN"):])
    ui={}
    for row in rows:
        if row.startswith("UI "):
            fields=row.split("|")[0].split()
            ui.setdefault(int(fields[1]),[]).append(list(map(float,fields[2:])))
    h,v=ui[3][-1],ui[4][-1]
    if not (h[10]<v[10] and h[7]<v[7] and h[2]==v[2] and h[3]==32696 and
            all(a[8]<=a[13]<=a[8]+a[9] and a[11]>0 for a in (h,v))):
        raise ValueError("Gesture, marker or selection mismatch")
    if (len({a[12] for a in ui[3]})<2 or not any("Frozen point saved" in row for row in rows)
        or not any("Discard the current frozen audio?" in row for row in rows)
        or any((root/f"editor-{n}.png").stat().st_size<5000 for n in (6,7))
        or ui[6][0][:11]!=ui[7][0][:11]):
        raise ValueError("Editor recreation or notices failed")
    position,_,pitch=struct.unpack_from("<3d",saved,21)
    recalls=[line.split() for line in rows if line.startswith("RECALL ")]
    if len(recalls)!=3:
        raise ValueError("Expected three committed recalls")
    _,block,p,t,pa,ta,np,nt=recalls[-1]
    if (position,pitch)!=(float(p),float(t)):
        raise ValueError("Wrong restored controls")
    for pid,at,value,last in ((100,pa,np,.33),(102,ta,nt,.625)):
        events=[(b,o,v) for b,i,o,v in trace["points"] if i==pid and b>=int(block)]
        if (not events or events[0]!=(int(block),int(at),float(value)) or
            abs(events[-1][-1]-last)>1e-6):
            raise ValueError(f"Lane {pid} failed to resume at the next host event")
    # Match the selected hit's dominant tag against the wet output after
    # old grains finish. Use the native recording at the actual drag block.
    raw=array("f",(root/"history.f32").read_bytes())
    if len(raw)!=trace["frames"]*4 or trace["block_sizes"]!=[256]:
        raise ValueError("Incomplete recording")
    drag=next(b for b,i,o,v in trace["points"] if i==100 and abs(v-h[6])<1e-6)
    wet=raw[(drag*256+8820)*4+2:(drag*256+17640)*4:4]
    start=round(h[13]*32696)
    hit=struct.unpack_from("<1000h",saved,108+start*2)
    def tag(samples,rate):
        def power(f):
            phase=tau*f/rate
            return sum(sum(v*fn(phase*n) for n,v in enumerate(samples))**2 for fn in (sin,cos))
        freq=max((80,240,960),key=power)
        if not power(freq)>1e-5:
            raise ValueError("Missing hit")
        return freq
    freq=tag(hit,32000)
    if tag(wet,44100)!=freq:
        raise ValueError("Wrong wet hit")
    evidence=dict(lanes=lanes,recalls=recalls,held_sha256=hashlib.sha256(saved[157:130941]).hexdigest(),
                  selected_hz=freq,duration_ms=[h[10],v[10]],frames=trace["frames"],
                  diagnostic=digest(root/"Cumulus.vst3/Contents/MacOS/Cumulus"))
    (root/"history-summary.json").write_text(json.dumps(evidence,indent=2))
    return evidence


def verify_voices(root):
    import math
    result=json.loads((root/"voices.json").read_text())
    rows=(root/"voices.log").read_text().splitlines()
    trace=trace_summary(rows[rows.index("CMLS_BEGIN"):])
    views={int(v[1]):list(map(float,v[2:])) for v in (row.split() for row in rows) if v[:1]==["VIEW"]}
    if not trace["echo"] or len(views)!=16 or len(result["cases"])!=16:
        raise ValueError("Incomplete host mode journey")
    saved=history_state(root,"original")
    if not (saved==history_state(root,"cancelMode")==history_state(root,"restored")):
        raise ValueError("Lost frozen mark during mode journey")
    if {round(v*3) for b,i,o,v in trace["points"] if i==111}!=set(range(4)):
        raise ValueError("Missing host mode edits")
    checked=[]
    for case in result["cases"]:
        q,m,serial=case["q"],case["m"],case["snap"]
        quality,mode,frozen,valid,capacity,tap,sweep,peak=views[serial]
        state=history_state(root,f"v{q}-{m}")
        actual=(6 if q%2 else 2) if m==3 else (32696,59384,65400,118776)[q]
        audible=any(float(fields[14])>0 for fields in (row.split() for row in rows)
                    if fields[:1]==["UI"] and serial-1<=int(fields[1])<=serial)
        if ((q,m) in checked or (quality,mode,frozen)!=(q,m,1) or capacity!=actual or
            not 0<valid<=capacity or not math.isfinite(peak) or (m==0 and valid!=capacity) or not audible or
            (root/f"editor-{serial}.png").stat().st_size<5000 or
            state[18:21]!=bytes((m,q,1)) or state[-130874:]!=saved[-130874:] or
            (m==1 and not 200<=sweep<=400) or (m==2 and not 200<=tap/(16 if q>=2 else 32)<=400)):
            raise ValueError(f"Inconsistent frozen state or display {case}, {views[serial]}")
        checked.append((q,m))
    (root/"voices-summary.json").write_text(json.dumps(dict(views=views,checked=checked,
        frames=trace["frames"],diagnostic=digest(root/"Cumulus.vst3/Contents/MacOS/Cumulus")),indent=2))


def history(root,voices=False,project=False,scan=None):
    import tempfile
    root=Path(tempfile.mkdtemp(prefix="history-",dir=root))
    print(root,flush=True)
    with (root/"diagnostics-build.log").open("w") as log:
        for cmd in (["cmake","-S",ROOT,"-B",ROOT/"build/trace","-DCMAKE_BUILD_TYPE=Release","-DCUMULUS_NATIVE_TRACE=ON"],
                    ["cmake","--build",ROOT/"build/trace","--target","Cumulus","--parallel","12"]):
            subprocess.run(cmd,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=900)
    if scan: shutil.copyfile(scan,root/"scan.xml")
    else: run(root)
    slot=root/"Cumulus.vst3"
    shutil.copytree(ROOT/"build/trace/scan/Cumulus.vst3",slot)
    phases=("insert","record","held","print") if project else ("insert","history","voices") if voices else ("insert","history")
    other="10617d88-fecb-431f-b081-3cdf610bc908" if project else None
    for phase in phases:
        result=launch(root,phase,slot,root/"scan.xml",other)
        verify_session(root,phase,slot,result)
    if project:
        from journey import verify_cycle
        slot.rename(root/"diagnostic.vst3")
        shutil.copytree(PLUGIN,slot)
        session=launch(root,"candidate",slot,root/"scan.xml",other)
        verify_session(root,"candidate",slot,session)
        verify_cycle(root,history_state,trace_summary,compare_audio)
        return root
    verify_history(root)
    if voices: verify_voices(root)
    return root


def main(root):
    result=dict(status="fail",measurements=[],limits=dict(missing=0),daw=HOST_HASH)
    try:
        offline=run(root)
        result["measurements"]=[dict(value=offline["scan_checks"],unit="scan checks"),
                                dict(value=len(offline["external"]),unit="external FX checks")]
        result["trace"]="observations.json"
        live,device=native(root,offline["candidate"])
        result.update(status="pass",trace="live.json",device=device["outputDevice"],
                      driver=device["audioDeviceType"],settings=device)
        result["measurements"].extend(dict(value=live[key],unit=key)
                                      for key in ("calls","bypass_calls","max_gap_us"))
    except (OSError,ValueError,subprocess.SubprocessError,ElementTree.ParseError,KeyError,IndexError) as error:
        result["error"]=str(error)
    (root/"case.json").write_text(json.dumps(result,indent=2))
    (root/"summary.txt").write_text(result["status"]+"\n"+result.get("error",
        "T018/T031 native project reopen, bypass and active WAV checks, granular journey replay. "
        "Queues, echo and suspension from separate diagnostic build. No DAW journey qualification.")+"\n")
    if len(sys.argv)==2 and result["status"]!="pass":
        return 1
    return 0


def integration(root):
    # Reuse the candidate catalog only inside this validation run.
    scan=root.parent/"probe/scan.xml"
    scan=scan if scan.exists() else None
    identity=digest(BINARY)
    project=history(root,project=True,scan=scan)
    recall=history(root,scan=project/"scan.xml")
    if digest(BINARY)!=identity or digest(project/"Cumulus.vst3/Contents/MacOS/Cumulus")!=identity:
        raise ValueError("Candidate changed during host run")
    with (root/"checks.log").open("w") as f:
        subprocess.run(["ctest","--test-dir",ROOT/"build","--no-tests=error","-V","-R",
                        "^(module_project|module_project_state|module_recall|state_codec|module_state|timing_intervals)$"],
                       stdout=f,stderr=subprocess.STDOUT,check=True,timeout=60)
    result=json.loads((project/"project-summary.json").read_text())
    result.update(candidate=identity,diagnostic=digest(project/"diagnostic.vst3/Contents/MacOS/Cumulus"),
                  project=project.name,recall=recall.name,host=HOST_HASH,
                  handoff=json.loads((recall/"history-summary.json").read_text()))
    (root/"integration.json").write_text(json.dumps(result,indent=2))


if __name__=="__main__":
    if sys.argv[1:2]==["--integration"]:
        integration(Path(sys.argv[2]).resolve())
    elif sys.argv[1:]==["--project"]:
        history(ROOT/"artifacts",project=True)
    elif sys.argv[1:]==["--voices"]:
        history(ROOT/"artifacts",True)
    elif sys.argv[1:]==["--history"]:
        history(ROOT/"artifacts")
    elif sys.argv[1:2]==["--verify-live"]:
        print(json.dumps(verify_live(Path(sys.argv[2]).resolve()),indent=2))
    else:
        sys.exit(main(Path(sys.argv[1]).resolve()))
