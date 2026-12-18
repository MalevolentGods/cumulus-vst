"""Summarize Instruments L1D MetricAggregationForProcess exports, never score timing."""
import json
import math
import statistics
import sys
import xml.etree.ElementTree as ET


def summarize(source):
    refs = {}
    buckets = {}
    metrics = ("cycle", "l1d_miss_ld_spec", "l1d_miss_st_spec")

    def value(node):
        if "ref" in node.attrib:
            return refs[node.get("ref")]
        result = node.get("fmt") if node.tag == "process" else node.text
        if "id" in node.attrib:
            refs[node.get("id")] = result
        return result

    for row in ET.parse(source).iter("row"):
        time, duration, process, count, _, name, precise = map(value, row)
        # Instruments also emits overlapping 10 ms rollups in this table.
        if precise != "1" or not process.startswith("trace_host (") or name not in metrics:
            continue
        bucket = buckets.setdefault(int(time), {})
        if int(duration) != 1000000 or name in bucket:
            raise ValueError("Expected unique 1 ms process counters")
        bucket[name] = int(count)

    if not buckets or any(len(v) != len(metrics) for v in buckets.values()):
        raise ValueError("Incomplete L1D metrics")
    # Exclude launch and CSV serialization in these diagnostic traces.
    start, end = min(buckets)+10**9, max(buckets)-10**9
    window = [v for t, v in buckets.items() if start <= t <= end]
    if not window:
        raise ValueError("Trace too short")
    result = {"observed_ms": len(window)}
    for name in metrics:
        values = sorted(v[name] for v in window)
        result[name] = dict(mean=statistics.mean(values), p50=statistics.median_low(values),
                            p99=values[math.ceil(.99*len(values))-1])
    return result


if __name__ == "__main__":
    print(json.dumps({path: summarize(path) for path in sys.argv[1:]}, indent=2))
