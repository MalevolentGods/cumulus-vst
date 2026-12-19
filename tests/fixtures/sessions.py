"""Independent little-endian state fixtures and recomputed CRC mutations.

Version 1 fixtures stay byte-identical to the released format. Each valid
version 1, 2 or 3 fixture also gets a `.upgraded` file: the version 4 stream
it must re-encode to, with Sync off, scatter centered, Tape and Feedback boost
at zero and Envelope centered where the older version lacks them
(BEADS_UPDATE.md)."""
from pathlib import Path
import struct
import sys
import zlib

def packet(payload,version=1):
    return b'CMLS'+struct.pack('<HHII',version,0,len(payload),zlib.crc32(payload))+payload


VERSION=4
# Bytes before each sound's capture length, by version.
HEADER={1:75,2:100,3:116,4:124}


def upgrade(raw):
    """Version 4 equivalent of a valid version 1, 2 or 3 stream."""
    version=raw[4]
    assert raw[:4]==b'CMLS' and version in (1,2,3) and raw[5:8]==b'\0\0\0'
    payload=raw[16:]
    out=bytearray(payload[:2])
    rest=payload[2:]
    head=HEADER[version]
    for _ in range(1+payload[1]):
        out+=rest[:head]
        if version<2:
            out+=b'\0'+struct.pack('<3d',.5,.5,.5)
        if version<3:
            out+=struct.pack('<2d',0,0)
        out+=struct.pack('<d',.5)
        size,=struct.unpack_from('<I',rest,head)
        out+=rest[head:head+4+size]
        rest=rest[head+4+size:]
    assert not rest
    return packet(bytes(out),VERSION)


def sound2(sync=0,scatter=(.5,.5,.5),position=.2,mode=0):
    return struct.pack('<BBB9dB3dI',mode,0,0,position,.4,.5,.2,.5,.45,.35,0,0,sync,*scatter,0)


def version2(root):
    for name,a,b in [('v2-live',sound2(),None),('v2-sync',sound2(1,(0,1,.25),.7,2),None),
                     ('v2-point',sound2(1,(.9,.5,.1)),sound2(0,(1,0,.5),.3))]:
        payload=bytes((0,int(b is not None)))+a+(b or b'')
        (root/(name+'.good')).write_bytes(packet(payload,2))
    for n,(pos,data) in enumerate([(75,b'\2'),(76,struct.pack('<d',float('nan'))),
                                   (84,struct.pack('<d',1.5)),(92,struct.pack('<d',-.1))]):
        buf=bytearray(b'\0\0'+sound2())
        buf[2+pos:2+pos+len(data)]=data
        (root/f'v2-part-{n}.bad').write_bytes(packet(bytes(buf),2))
    # A version 1 body labeled version 2, and the reverse, are rejected.
    (root/'v2-short.bad').write_bytes(packet(b'\0\0'+sound(),2))
    (root/'v1-long.bad').write_bytes(packet(b'\0\0'+sound2(),1))
    for good in root.glob('v2-*.good'):
        good.with_suffix('.upgraded').write_bytes(upgrade(good.read_bytes()))


def sound3(tape=0,boost=0,sync=0,scatter=(.5,.5,.5),position=.2,mode=0):
    return struct.pack('<BBB9dB3d2dI',mode,0,0,position,.4,.5,.2,.5,.45,.35,0,0,sync,*scatter,tape,boost,0)


def version3(root):
    for name,a,b in [('v3-live',sound3(),None),('v3-tape',sound3(.7,0,1,(.2,.5,.9),.6,2),None),
                     ('v3-point',sound3(0,1),sound3(1,.25,0,(1,0,.5),.3,1))]:
        payload=bytes((0,int(b is not None)))+a+(b or b'')
        (root/(name+'.good')).write_bytes(packet(payload,3))
    for n,(pos,data) in enumerate([(100,struct.pack('<d',float('nan'))),(100,struct.pack('<d',1.5)),
                                   (108,struct.pack('<d',-.1)),(108,struct.pack('<d',float('inf')))]):
        buf=bytearray(b'\0\0'+sound3())
        buf[2+pos:2+pos+len(data)]=data
        (root/f'v3-part-{n}.bad').write_bytes(packet(bytes(buf),3))
    # Version 2 bodies labeled version 3, and the reverse, are rejected.
    (root/'v3-short.bad').write_bytes(packet(b'\0\0'+sound2(),3))
    (root/'v2-long.bad').write_bytes(packet(b'\0\0'+sound3(),2))
    for good in root.glob('v3-*.good'):
        good.with_suffix('.upgraded').write_bytes(upgrade(good.read_bytes()))


def sound4(envelope=.5,tape=0,boost=0,mode=0,position=.2):
    return struct.pack('<BBB9dB3d3dI',mode,0,0,position,.4,.5,.2,.5,.45,.35,0,0,0,.5,.5,.5,tape,boost,envelope,0)


def version4(root):
    for name,a,b in [('v4-live',sound4(),None),('v4-hit',sound4(0,.3),None),
                     ('v4-point',sound4(1,0,.5,1),sound4(.25,1,0,0,.7))]:
        payload=bytes((0,int(b is not None)))+a+(b or b'')
        (root/(name+'.good')).write_bytes(packet(payload,4))
    for n,data in enumerate([struct.pack('<d',float('nan')),struct.pack('<d',1.01),struct.pack('<d',-1e-9)]):
        buf=bytearray(b'\0\0'+sound4())
        buf[2+116:2+124]=data
        (root/f'v4-part-{n}.bad').write_bytes(packet(bytes(buf),4))
    (root/'v5.bad').write_bytes(packet(b'\0\0'+sound4(),5))
    (root/'v4-short.bad').write_bytes(packet(b'\0\0'+sound3(),4))
    (root/'v3-long.bad').write_bytes(packet(b'\0\0'+sound4(),3))

def sound(held=None,position=.2):
    cap=b''
    if held is not None:
        cap=struct.pack('<BIHI',1,0,0,held)+struct.pack('<hh',1100,-700)*held
    return struct.pack('<BBB9dI',0,0,int(held is not None),position,.4,.5,.2,.5,.45,.35,0,0,len(cap))+cap

def corpus(root):
    root.mkdir(exist_ok=True,parents=True)
    live=sound()
    full=sound(32696)
    for name,a,b in [('live',live,None),('empty',sound(0),None),('point',live,sound(57,.8)),
                     ('two',full,full),('both',sound(16),sound(10,.6))]:
        payload=bytes((1,int(b is not None)))+a+(b or b'')
        (root/(name+'.good')).write_bytes(packet(payload))
    raw=(root/'both.good').read_bytes()
    for i in (0,3,4,6,8,12,16,32,len(raw)-1):
        bad=bytearray(raw)
        bad[i]^=1
        (root/f'crc-{i}.bad').write_bytes(bad)
        (root/f'truncated-{i}.bad').write_bytes(raw[:i])
    for index,offset in enumerate((2,2+len(sound(16)))):
        for n,(pos,data) in enumerate([(0,b'\4'),(1,b'\4'),(2,b'\2'),(3,struct.pack('<d',float('nan'))),
                    (11,struct.pack('<d',1.01)),(75,b'\xff'*4),(79,b'\2'),(80,b'\1'),
                    (84,b'\1'),(86,b'\xff'*4)]):
            buf=bytearray(raw[16:])
            buf[offset+pos:offset+pos+len(data)]=data
            (root/f'part-{index}-{n}.bad').write_bytes(packet(buf))
    for i,payload in enumerate((raw[16:]+b'x',raw[16:-1],b'\2'+raw[17:],b'\1\2'+raw[18:],
                               bytes(524288))):
        (root/f'size-{i}.bad').write_bytes(packet(payload))


def variants(root):
    def held(mode,quality,payload):
        return struct.pack('<BBB9dI',mode,quality,1,.2,.4,.5,.2,.5,1,.35,0,0,len(payload))+payload
    def save(name,a,b,valid):
        (root/(name+('.good' if valid else '.bad'))).write_bytes(packet(b'\0\1'+a+b))
    for q,capacity in enumerate((32696,59384,65400,118776)):
        channels=1 if q%2 else 2
        banks=6 if q%2 else 2
        period=4000 if q>=2 else 8000
        width=1 if q>=2 else 2
        for m in range(3):
            payload=struct.pack('<BIHI',1,period,500,capacity)+bytes([42])*capacity*channels*width
            save(f'time-{q}-{m}',held(m,q,payload),sound(0),True)
        for tap,ticks in [(128,0),(capacity-63,0),(0,9),(0,10001)]:
            payload=struct.pack('<BIHI',1,tap,ticks,0)
            save(f'timing-{q}-{tap}-{ticks}',sound(),held(2,q,payload),False)
        def spectrum(bits,mask=(1<<banks)-1):
            data=struct.pack('<I',bits)*2032*banks+struct.pack('<H',0xffff)*4064
            return held(3,q,struct.pack('<BIHB',2,0,0,mask)+data*channels)
        for bits in (0,0x4dffffff,0x4e000000):
            save(f'spectral-{q}-{bits}',spectrum(bits),spectrum(0),True)
        for bits in (0x4e000001,0xff800000,0x7f800000,0x7fc00000,0xbf800000):
            for half in (0,1):
                a,b=spectrum(0),spectrum(bits)
                save(f'domain-{q}-{bits}-{half}',a if half else b,b if half else a,False)
        save(f'mask-{q}',sound(),spectrum(0,1<<banks),False)
    with (root.parent/'extremes.bin').open('rb') as source:
        for q,banks in enumerate((2,6)):
            for signal in range(7):
                data=source.read(2032*(banks+1)*4)
                assert len(data)==2032*(banks+1)*4
                cap=struct.pack('<BIHB',2,0,0,(1<<banks)-1)+data*(2-q)
                save(f'extreme-{q}-{signal}',held(3,q,cap),sound(),True)


if __name__=='__main__':
    root=Path(sys.argv[1])
    for old in root.glob('*.*'):
        if old.suffix in ('.good','.bad','.upgraded'):
            old.unlink()
    corpus(root)
    variants(root)
    for good in root.glob('*.good'):
        good.with_suffix('.upgraded').write_bytes(upgrade(good.read_bytes()))
    version2(root)
    version3(root)
    version4(root)
