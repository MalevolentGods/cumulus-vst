"""Join single-instance 96 kHz trace_host samples to Instruments thread states."""
import csv
import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET
from collections import Counter

def correlate(folder):
    times = {}
    for line in (folder/'trace.log').read_text().splitlines():
        if line.startswith('anchor '):
            _, a, b = line.split()
            times[int(a)] = int(b)
    tree = ET.parse(folder/'schedule.xml')
    ids = {e.get('id'): e for e in tree.iter() if 'id' in e.attrib}
    def get(row, key):
        e = row.find(key)
        if e is not None and 'ref' in e.attrib:
            return ids[e.get('ref')]
        return e
    bounds = []
    threads = set()
    for row in tree.iter('row'):
        if row.find('uint64') is None or get(row,'signpost-name').text != 'CumulusClock':
            continue
        a = int(get(row,'uint64').text)
        t = int(get(row,'event-time').text)
        bounds.append((t-times[a]*125//3-1,t-a*125//3+1))
        threads.add(get(row,'thread').get('id'))
    if len(threads)!=1 or len(bounds)<2:
        raise ValueError('Missing clock anchors')
    low,high=max(x for x,y in bounds),min(y for x,y in bounds)
    if low>high:
        raise ValueError(f'Clock anchors disagree {low} {high}')
    spans=[]
    for row in tree.iter('row'):
        if row.find('thread-state') is None or get(row,'thread').get('id') not in threads:
            continue
        start=int(get(row,'start-time').text)
        core=get(row,'core')
        spans.append((start,start+int(get(row,'duration').text),get(row,'thread-state').text,
                      core.get('fmt') if core is not None else None))
    spans.sort()
    counts=Counter()
    peaks=[]
    i=0
    with (folder/'trace.csv').open() as stream:
        for r in csv.DictReader(stream):
            if int(r['frames'])!=1:
                continue
            start=int(r['start_tick'])*125//3+low
            end=(int(r['end_tick'])+1)*125//3+high
            while i<len(spans) and spans[i][1]<=start:
                i+=1
            j=i
            matches=[]
            while j<len(spans) and spans[j][0]<end:
                a,b,state,cpu=spans[j]
                matches.append((state,cpu,min(end,b)-max(start,a)))
                j+=1
            counts[','.join(x[0] for x in matches) or 'missing']+=1
            if int(r['ns'])>3645:
                peaks.append(dict(call=int(r['call']),ns=int(r['ns']),start=start,states=matches))
    return dict(anchors=len(bounds),offset_bounds_ns=[low,high],counts=counts,peaks=peaks)

if __name__=='__main__':
    print(json.dumps(correlate(Path(sys.argv[1])),indent=2))
