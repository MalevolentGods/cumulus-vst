# Granular history and recall on macOS

Run `python3 tools/validate.py --profile fast` for the staged bundle including
the AppKit gesture test. Run `python3 tools/host/openstudio.py --history` on
a logged-in Mac for the native pilot. `python3 tools/study.py --pilot` drives
that journey with the study prompts and anonymous response rehearsal. Use
`--interactive` with `--pilot` for a rehearsal response. Neither path creates
a counted participant or infers recognition from control movement.

The private OpenStudio copy uses its pinned 0.1.09 project store to create
and read Position and Pitch lanes. A separate diagnostic VST3 receives
AppKit events on its own embedded view. Only that build contains the
pointer driver and trace buffers. The uninstrumented bundle runs the native
scan, external FX tests and the module editor test. Each native run retains
its saved project, actual UI snapshots, device settings, component streams,
block log, inputs, outputs and queue points in a new history directory.

In the 2026-12-16 run under `artifacts/history-p_w68edp`, selecting a hit
matched the 240 Hz tag in the captured ring and wet output. Duration changed
from 96.9375 to 179.5625 ms. Both recalls returned identical state, cancel
left the sound unchanged, and reset preserved the entire marked record.
The project editor kept all eight lane points unchanged. OpenStudio sends
points on samples 0 and 255 of a 256-frame block even between drawn edits.
During read automation the recalled values therefore yield immediately.
The module and scheduler tests separately cover lanes with gaps before their
first events. Earlier diagnostics retained only the final point per queue,
which incorrectly suggested a late first event. Retain the complete trace.

This is a development rehearsal. Listening, participant acceptance, the
other modes, long-duration timing and cross-host qualification remain open.
