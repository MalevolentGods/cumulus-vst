"""Independent, offline, single-channel M and X measurements at original gain."""
from array import array
import json
import math
import secrets
import sys
import wave

FLOOR = 10**(-90/20)


def valid(x):
    return len(x) > 0 and all(map(math.isfinite, x))


def rms(x):
    return math.sqrt(math.fsum(v*v for v in x)/len(x))


def db(ratio):
    return 20*math.log10(ratio)


def level_ok(x,y):
    if len(x)!=len(y) or not valid(x) or not valid(y):
        return False
    a,b = rms(x),rms(y)
    return a>0 and b>0 and abs(db(b/a))<=1


def silent(x,reset=False):
    return valid(x) and (not any(x) if reset else rms(x)<FLOOR)


def duration_ok(a,b):
    return 0<a<math.inf and 0<b<math.inf and abs(b-a)<=.1*a


def events_ok(a,b,rate):
    return (rate>0 and len(a)==len(b) and valid(a) and valid(b) and
            all(min(i,j)>=0 and abs(i-j)<=rate*.005 for i,j in zip(a,b)))


def hits_ok(x,y,windows,rate):
    if len(x)!=len(y) or not valid(x) or not valid(y):
        return False
    a,b = [],[]
    for start,end in windows:
        if not 0<=start<end<=len(x):
            return False
        threshold = max(map(abs,x[start:end]))*.1
        if threshold<FLOOR:
            return False
        for channel,events in ((x,a),(y,b)):
            hit = next((i for i in range(start,end) if abs(channel[i])>=threshold),None)
            if hit is None:
                return False
            events.append(hit)
    return events_ok(a,b,rate)


def fundamental(x,rate):
    if not valid(x) or silent(x):
        return None
    # First strong local autocorrelation maximum, with parabolic lag refinement.
    length = min(len(x)//2,rate//10)
    mean = math.fsum(x)/len(x)
    data = [v-mean for v in x[:2*length]]
    base = data[:length]
    energy = rms(base) if base else 0
    if not energy:
        return None
    prev,cur = 0.,1.
    for lag in range(1,min(length,rate//40+2)):
        segment = data[lag:lag+length]
        scale = energy*rms(segment)*length
        if not scale:
            return None
        nxt = math.fsum(a*b for a,b in zip(base,segment))/scale
        if lag>2 and cur>.8 and prev<cur>=nxt:
            return rate/(lag-1+.5*(prev-nxt)/(prev-2*cur+nxt))
        prev,cur = cur,nxt


def pitch_ok(x,y,rate):
    a,b = fundamental(x,rate),fundamental(y,rate)
    return bool(a and b and abs(1200*math.log2(b/a))<=10)


def decay(x,rate):
    if not valid(x):
        return 0
    n = round(.02*rate)
    levels = [rms(x[i:i+n]) for i in range(0,len(x)-n+1,n)]
    if not levels or max(levels)<FLOOR:
        return 0
    peak = levels.index(max(levels))
    for i in range(peak+1,len(levels)-4):
        if max(levels[i:i+5])<=levels[peak]*.01:
            return (i-peak)*n
    return 0


def decay_ok(x,y,rate):
    return duration_ok(decay(x,rate),decay(y,rate))


def random_ok(a,b):
    if len(a)!=3 or len(b)!=3:
        return False
    if any(len(row)!=3 or not valid(row) or min(row)<=0 for rows in (a,b) for row in rows):
        return False
    def totals(rows):
        starts,left,right = map(sum,zip(*rows))
        return starts,left/right
    starts,ratio = totals(a)
    actual,balance = totals(b)
    return duration_ok(starts,actual) and abs(db(balance/ratio))<=2


def transition_ok(x,y,rate,*,removed=None):
    if len(x)!=len(y) or not valid(x) or not valid(y):
        return False
    n = round(.01*rate)
    def metrics(samples):
        prev = 0.
        for i in range(0,len(samples),n):
            block = samples[i:i+n]
            jump = max(abs(a-b) for a,b in zip([prev,*block[:-1]],block))
            yield rms(block),jump
            prev = block[-1]
    last = None
    rising = 0
    for i,((a,j),(b,k)) in enumerate(zip(metrics(x),metrics(y))):
        if k>j+.05 or (a<FLOOR<=b):
            return False
        if last:
            u,v = last
            if min(a,b,u,v)>=FLOOR and abs(db(b/v)-db(a/u))>1:
                return False
            if removed is not None and i*n>=removed:
                rising = rising+1 if b>max(v,FLOOR) else 0
                if rising>=10:
                    return False
        last = a,b
    return True


def align(samples,count,rate):
    delay = round(.004*rate)
    if count<=0 or len(samples)<delay+count:
        raise ValueError("Truncated compensated render")
    return samples[delay:delay+count]


def resample(x,source,target):
    """Zero-phase windowed sinc with zero padding and rational sample positions."""
    if not valid(x) or min(source,target)<=0:
        raise ValueError("Invalid signal or rate")
    cutoff = min(1,target/source)
    radius = math.ceil(32/cutoff)
    phases = {}
    out = []
    for j in range(round(len(x)*target/source)):
        base,rem = divmod(j*source,target)
        if rem not in phases:
            taps = []
            for i in range(1-radius,radius+1):
                t = i-rem/target
                z = math.pi*t*cutoff
                w = .42+.5*math.cos(math.pi*t/radius)+.08*math.cos(2*math.pi*t/radius)
                taps.append((i,cutoff*w*(math.sin(z)/z if z else 1)))
            phases[rem] = taps
        out.append(math.fsum(x[base+i]*v for i,v in phases[rem] if 0<=base+i<len(x)))
    return out


def excerpts(root,x,y,rate,windows):
    if len(x)!=len(y) or not valid(x) or not valid(y):
        raise ValueError("Invalid listening pair")
    def active(data):
        return [v for a,b in windows for v in data[a:b]]
    levels = [rms(active(data)) for data in (x,y)]
    if min(levels)<FLOOR or max(map(abs,(*x,*y)))>1:
        raise ValueError("Cannot match silent or clipped excerpt")
    order = ["reference","candidate"]
    secrets.SystemRandom().shuffle(order)
    key = dict(zip("AB",order))
    originals = dict(reference=x,candidate=y)
    def save(name,data):
        pcm = array("h",(round(32767*v) for v in data))
        if sys.byteorder!="little":
            pcm.byteswap()
        with wave.open(str(root/(name+".wav")),"wb") as stream:
            stream.setparams((1,2,rate,0,"NONE","uncompressed"))
            stream.writeframes(pcm.tobytes())
        return rms(active(pcm))
    matched = []
    for label,name in key.items():
        data = originals[name]
        save(name,data)
        gain = min(levels)/rms(active(data))
        matched.append(save(label,[v*gain for v in data]))
    if min(matched)<=0 or abs(db(matched[0]/matched[1]))>.1:
        raise ValueError("Quantized pair outside 0.1 dB")
    (root/"private-key.json").write_text(json.dumps(key))


if __name__ == "__main__":
    from pathlib import Path
    import unittest
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
    suite = unittest.defaultTestLoader.loadTestsFromName("tests.integration.test_comparison")
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    if not result.wasSuccessful() or not result.testsRun:
        sys.exit(1)
    (Path(sys.argv[1])/"case.json").write_text(json.dumps(dict(status="pass",
        measurements=[dict(value=result.testsRun,unit="tests")],
        limits=dict(level_db=1,pitch_cents=10,onset_ms=5,duration_percent=10,
                    silence_db=-90,jump=.05,step_db=1,match_db=.1))))
