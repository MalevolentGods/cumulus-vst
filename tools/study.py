"""Rehearse U1/U2 using the disposable Mac host. Never add pilots to study counts."""
from pathlib import Path
import argparse
import json
import sys
import uuid

PROMPTS = [
    "Hold a recognizable hit, reshape it, then return to live sound.",
    "Mark a sound you like, vary it, then recover it.",
    "Rate ‘I wanted to keep exploring’ from 1 to 5.",
    "What gesture would you reuse? Leave out personal details.",
]


class Pilot:
    def __init__(self):
        self.start = None
        self.record = dict(session=uuid.uuid4().hex, counted=False, prompts=PROMPTS,
                           events=[], source="scripted rehearsal")

    def event(self, timestamp, action):
        if action not in ("first-view", "reset", "hold", "reshape", "live", "mark", "vary", "recover"):
            raise ValueError("Unknown action")
        if self.start is None:
            if action != "first-view":
                raise ValueError("Missing timer origin")
            self.start = timestamp
        elapsed = timestamp-self.start
        events = self.record["events"]
        if elapsed < 0 or (events and (elapsed < events[-1]["ms"] or action == "first-view")):
            raise ValueError("Invalid timer")
        events.append(dict(ms=elapsed, action=action))

    def response(self, rating, gesture):
        if rating not in range(1,6) or len(gesture)>500:
            raise ValueError("Invalid response")
        self.record["response"] = dict(rating=rating,gesture=gesture)


def rehearse(root, interactive=False):
    pilot = Pilot()
    for t, action in json.loads((root/"history.json").read_text())["pilot"]:
        pilot.event(t,action)
    if set(e["action"] for e in pilot.record["events"]) != {
            "first-view","reset","hold","reshape","live","mark","vary","recover"}:
        raise ValueError("Incomplete launch or reset rehearsal")
    if interactive:
        pilot.response(int(input(PROMPTS[2]+" ")),input(PROMPTS[3]+" "))
    else:
        # Exercise the response handler and discard the test input.
        pilot.response(1,"test")
        if pilot.record.pop("response") != {"rating":1,"gesture":"test"}:
            raise ValueError("Failed response capture")
        pilot.record["response_check"] = "synthetic input discarded"
    (root/"pilot.json").write_text(json.dumps(pilot.record,indent=2)+"\n")
    return pilot.record


if __name__=="__main__":
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
    from tools.host.openstudio import ROOT, history
    parser=argparse.ArgumentParser()
    parser.add_argument("--pilot",action="store_true",required=True)
    parser.add_argument("--interactive",action="store_true")
    args=parser.parse_args()
    for prompt in PROMPTS[:2]:
        print(prompt,flush=True)
    root=history(ROOT/"artifacts")
    rehearse(root,args.interactive)
    print(root/"pilot.json")
