"""Pin versioned sessions, normalized queues and stereo playback from the staged module.

Each release corpus under tests/compat/v<N> stays immutable. Older corpora must
still load and render identically; their states re-encode in the current
version as computed independently by `upgrade`."""
from array import array
from hashlib import sha256
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED
import zlib

ROOT=Path(__file__).resolve().parents[1]
BASE=ROOT/"tests/compat"
# State versions that have shipped in a release.
RELEASED=(1,)
VERSION=4
HOST=ROOT/"build"/("module_host.exe" if os.name=="nt" else "module_host")
MODULE=ROOT/"build/scan/Cumulus.vst3"
NAMES="Position Size Pitch Density Texture Dry/Wet Stereo_Spread Feedback Reverb Freeze Trigger Mode Bypass".split()
DEFAULTS=[.2,.4,.5,.2,.5,.45,.35,0,0,0,0,0,0]
IDENTITY_V1=dict(processor="7044BEB7-D998-44DD-80E7-D12F065A7357",
              controller="AB44F18F-7A6F-408E-8A28-9DB98B74C260",
              parameters=[dict(id=100+i,name=name.replace("_"," "),default=DEFAULTS[i],
                               steps=0 if i<9 else 3 if i==11 else 1)
                          for i,name in enumerate(NAMES)],
              normalization="Clamp [0,1]. Round discrete ties upward. Pitch = 96*x - 48 semitones.",
              modes=["Granular","Stretch","Looping Delay","Spectral"],
              spectral_limit=2**29,rate=44100,channels=2,format="float32le")
# Version 2 adds tempo sync and per-grain scatter, version 3 Tape and
# Feedback boost (BEADS_UPDATE.md).
IDENTITY_V2=dict(IDENTITY_V1,parameters=IDENTITY_V1["parameters"]+
              [dict(id=113,name="Sync",default=0,steps=1)]+
              [dict(id=114+i,name=name+" Scatter",default=.5,steps=0)
               for i,name in enumerate(("Position","Size","Pitch"))])
IDENTITY_V3=dict(IDENTITY_V2,parameters=IDENTITY_V2["parameters"]+
              [dict(id=117,name="Tape",default=0,steps=0),
               dict(id=118,name="Feedback Boost",default=0,steps=0)])
# Version 4 adds the grain Envelope.
IDENTITY=dict(IDENTITY_V3,parameters=IDENTITY_V3["parameters"]+
              [dict(id=119,name="Envelope",default=.5,steps=0)])
# Bytes before each sound's capture length, by version.
HEADER={1:75,2:100,3:116,4:124}


def identity(version):
    return {1:IDENTITY_V1,2:IDENTITY_V2,3:IDENTITY_V3}.get(version,IDENTITY)


def upgrade(state,version):
    """Current-version stream for a valid older one: Sync off, scatter
    centered, Tape and Feedback boost at zero, Envelope centered."""
    if version==VERSION:
        return state
    assert version in HEADER and state[:8]==b"CMLS"+bytes((version,0,0,0))
    payload,out=state[16:],bytearray(state[16:18])
    rest=payload[2:]
    head=HEADER[version]
    for _ in range(1+payload[1]):
        size,=struct.unpack_from("<I",rest,head)
        out+=rest[:head]
        if version<2:
            out+=b"\0"+struct.pack("<3d",.5,.5,.5)
        if version<3:
            out+=struct.pack("<2d",0,0)
        out+=struct.pack("<d",.5)+rest[head:head+4+size]
        rest=rest[head+4+size:]
    if rest:
        raise ValueError(f"Trailing bytes in a version {version} stream")
    return b"CMLS"+struct.pack("<HHII",VERSION,0,len(out),zlib.crc32(out))+bytes(out)


def sound(q,m,kind,position):
    cap=b""
    channels=2-q%2
    if kind!="live":
        if m==3:
            banks=6 if q%2 else 2
            mask=0 if kind=="empty" else (1<<banks)-1
            mag=bytearray(banks*2032*4)
            if mask:
                for bank in range(banks):
                    struct.pack_into("<f",mag,(bank*2032+31+bank)*4,32.)
            cap=struct.pack("<BIHB",2,0,0,mask)+(mag+bytes(8128))*channels
        else:
            frames=0 if kind=="empty" else (32696,59384,65400,118776)[q]
            tap=(4000 if q>=2 else 8000) if kind=="tap" else 0
            period=bytes([0x99,0x24,0x88,0x30]) if q>=2 else struct.pack("<hhhh",900,-320,750,30)
            cap=struct.pack("<BIHI",1,tap,500 if frames and m==1 else 0,frames)
            cap+=period*(frames*channels//4)
    return struct.pack("<BBB9dI",m,q,bool(cap),position,.4,.5,.2,.5,.8,.35,0,0,len(cap))+cap


def examples():
    for q in range(4):
        for m in range(4):
            for kind in ["empty","live","held"]+(["tap"] if m==2 else []):
                for point in [0,1]:
                    data=bytes([point,point])+sound(q,m,kind,.2)
                    if point:
                        data+=sound(q,m,kind,.7)
                    yield f"q{q}-m{m}-{kind}-p{point}",b"CMLS"+struct.pack("<HHII",1,0,len(data),zlib.crc32(data))+data


def replay(work,state,events,source):
    path=work/"case"
    path.with_suffix(".state").write_bytes(state)
    path.with_suffix(".events").write_bytes(events)
    path.with_suffix(".input").write_bytes(source)
    subprocess.run([HOST,MODULE,path,"replay"],timeout=15,check=True)
    restored=path.with_suffix(".restored").read_bytes()
    pcm=path.with_suffix(".expected").read_bytes()
    if len(pcm)!=len(source) or not all(map(math.isfinite,array("f",pcm))):
        raise ValueError("Incomplete or invalid compatibility render")
    return restored,pcm


def generate(folder,work):
    if folder.exists():
        raise FileExistsError("Preserve existing compatibility evidence")
    folder.mkdir(parents=True)
    entries={}
    events=("512 112 0 0\n"+"512\n"*5+
            "512 100 15 0.45 101 15 0.52 102 32 0.53 103 45 0.33 104 60 0.41 105 85 0.83 106 99 0.8 107 113 0.1 108 125 0.12 110 142 1 110 210 0\n"+
            "512\n"*5+"512 109 7 0 111 93 0 112 210 1 112 490 0\n"+"512\n"*3).encode()
    source=array("f",(.08*math.sin(i*f) for i in range(8192) for f in (.029,.041))).tobytes()
    with ZipFile(folder/"examples.zip","x",ZIP_DEFLATED) as archive:
        def put(name,content):
            archive.writestr(name,content)
            entries[name]=sha256(content).hexdigest()
        put("input.f32",source)
        put("lanes.events",events)
        for name,state in examples():
            state=upgrade(state,1)
            restored,pcm=replay(work,state,events,source)
            if restored!=state:
                raise ValueError("Round trip changed "+name)
            put(name+".state",state)
            put(name+".f32",pcm)
    manifest=dict(version=VERSION,review="provisional",identity=IDENTITY,sha256=entries)
    (folder/"manifest.json").write_text(json.dumps(manifest,indent=2)+"\n")


def check(folder,version,work):
    doc=json.loads((folder/"manifest.json").read_text())
    if doc["version"]!=version or doc["identity"]!=identity(version):
        raise ValueError("Changed release identity or parameter contract")
    with ZipFile(folder/"examples.zip") as archive:
        def read(name):
            data=archive.read(name)
            if sha256(data).hexdigest()!=doc["sha256"][name]:
                raise ValueError("Altered golden "+name)
            return data
        names={n.removesuffix(".state") for n in archive.namelist() if n.endswith(".state")}
        if not names or (version==1 and names!={name for name,_ in examples()}):
            raise ValueError("Incomplete compatibility matrix")
        events,source=read("lanes.events"),read("input.f32")
        for name in sorted(names):
            state=read(name+".state")
            restored,pcm=replay(work,state,events,source)
            expected=upgrade(state,version)
            if restored!=expected or pcm!=read(name+".f32"):
                raise ValueError("Incompatible state or render "+name)
        return len(names)


def main(create=False):
    with tempfile.TemporaryDirectory() as tmp:
        work=Path(tmp)
        if create:
            generate(work/"new",work)
            dest=BASE/f"v{VERSION}"
            dest.parent.mkdir(parents=True,exist_ok=True)
            if dest.exists():
                raise FileExistsError("Refusing to replace a versioned corpus")
            import shutil
            shutil.copytree(work/"new",dest)
        # Released corpora are required. A corpus for an unreleased version is
        # created and reviewed at release, so it may be missing until then.
        missing=[v for v in RELEASED if not (BASE/f"v{v}").exists()]
        if missing:
            raise FileNotFoundError(f"Missing released compatibility corpus v{missing[0]}")
        return sum(check(BASE/f"v{i}",i,work) for i in range(1,VERSION+1)
                   if i in RELEASED or (BASE/f"v{i}").exists())


if __name__=="__main__":
    count=main(sys.argv[1:]==["--create-provisional"])
    print(count,"state and automation replays passed")
    if len(sys.argv)>2:
        (Path(sys.argv[1])/"case.json").write_text(json.dumps(dict(status="pass",
            measurements=[dict(value=count,unit="compatibility examples")],limits=dict(mismatches=0))))
