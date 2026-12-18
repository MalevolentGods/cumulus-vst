"""All nominal and split calls. Retain both sides of asymmetric splits."""
import itertools
import json
from pathlib import Path
import sys

RATES=(44100,48000,96000)
BLOCKS=(64,128,256,512,1024)
SPLITS=(1,2,4,8,16,32,63)
MODES=("real-time","offline")


def cells():
    return itertools.product(RATES,BLOCKS,("stereo","dual-mono"),(1,2),range(4),range(4),MODES)


def fragments():
    for rate,split,n,mode in itertools.product(RATES,SPLITS,(1,2),MODES):
        for side,size in enumerate((split,64-split)):
            yield rate,size,"fragment",n,split,side,mode


def coverage(rows):
    required=set(cells())|set(fragments())
    return set(rows)==required and all(set(r)==set(range(1,8)) and all(v is True for v in r.values())
                                       for r in rows.values())


if __name__=="__main__":
    plan=dict(nominal=list(cells()),fragments=list(fragments()),required=[f"R{i}" for i in range(1,8)])
    Path(sys.argv[1]).write_text(json.dumps(plan,indent=2))
