"""Summarize a one-instance CUMULUS_EVENT_PROFILE trace. Never score budgets here."""
import csv
import json
import statistics
import sys
from pathlib import Path


def breakdown(prefix):
    with prefix.with_suffix(".csv").open() as stream:
        host = {int(r["call"]): r for r in csv.DictReader(stream) if r["frames"] == "1"}
    with prefix.with_name(prefix.name+"-stages.csv").open() as stream:
        reader = csv.DictReader(stream)
        stages = reader.fieldnames[2:]
        rows = {int(r["call"]): {k: int(r[k]) for k in stages}
                for r in reader if r["frames"] == "1"}
    groups = {}
    for i, r in host.items():
        move, freeze = int(r["position_event"]), int(r["freeze_event"])
        if i >= 48 and not (move or freeze):
            continue
        group = ("cold" if i == 0 else "position+freeze" if move and freeze else
                 "position" if move else "freeze-on" if freeze and (i//1501)%2 == 0
                 else "freeze-off" if freeze else "early")
        groups.setdefault(group, []).append(dict(call=i, host_ns=int(r["ns"]), **rows[i]))
    return {k: dict(count=len(g), median_ns={stage: statistics.median(x[stage] for x in g)
                                            for stage in ["host_ns", *stages]},
                    worst=max(g, key=lambda x: x["host_ns"])) for k, g in groups.items()}


if __name__ == "__main__":
    print(json.dumps(breakdown(Path(sys.argv[1])), indent=2))
