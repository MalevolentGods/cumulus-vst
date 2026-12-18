# T019 · Stereo transform and conversion feasibility

Build the Release probe on this Mac and run the paced comparison from the repository root.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target schedule_probe
python3 tools/host/schedule.py --paced --buffered
```

Each run keeps the conversion control, whole-hop diagnostic, three sliced trials and summary in a new directory under `artifacts/probe/`. The latest summary also goes to `artifacts/probe/schedule.json`. Omit `--buffered` to exercise the direct stream. A smoke run tests the harness and cannot establish timing feasibility.

## What is timed

A Mach time constraint paces one nominal 64-frame period. A split invokes both parts consecutively. Each part has its own stopwatch and uses its actual frame count for the [plan limits](../../specs/001-clouds-vst/plan.md#qualification-matrix-and-budgets). A serial pair shares one stopwatch. A late period fails both rows in that split. The whole-hop diagnostic measures the cost of doing both channels at once. Only the conversion control and the three trials of the proposed schedule gate the result.

There are 128 incoming hop boundaries per rate, split and instance count. The first period runs before any grid shift. Untimed alignment samples change where subsequent boundaries fall in the 64-frame period. A queued boundary must run within another timed period before shifting the grid. Sum `input_hops` and `stereo_hops` separately across both parts to verify coverage. In the conversion control these mark the equivalent 1024-frame boundaries without FFT work.

- `peak_call` counts from one within that fragment size. `first_input_frame` is the host offset of its first timed input. Compare `first_ns` with `max_ns` to distinguish first-call cost.
- `peak_conversions` counts host frames rendered per instance during the slowest call. Zero means that the probe only exchanged queued audio. `peak_core_frames` counts internal frames. Zero internal frames alone does not exclude an output convolution.
- `peak_interrupted` detects an involuntary process context switch around the slowest call. A false reading cannot rule out interrupts or cache effects. All measured times count.

## Four-frame queue

Reserve four stereo frames from the existing alignment allowance. The queue contains a prefix of ready output followed by unprocessed input. Calls of one to four frames render only enough pending input to supply the requested output, then append new input. A continuous run of one-frame calls reaches steady state after four calls, rendering one frame per call. Longer calls clear at most four outstanding inputs and render their own frames. The bound is therefore n conversions for n ≤ 4 and n + 4 otherwise. There is no worker thread.

The probe compares stereo output with a direct stream using seed 42, sustained one-frame delivery, mixed partitions, Freeze transitions and a four-frame drain. The first four frames must be silent and every following sample must match exactly. A separate impulse test checks the delay increase and reserves another millisecond for assembly. The production adapter must retain the original sample indices for automation, compensate within the fixed 4 ms and verify full plug-in latency separately.

This is a schedule experiment using fixed spectral controls without gate glitch. Full C6 qualification requires the staged module, longer paced workloads and native DAW evidence.

## Mac feasibility decision · 2026-12-16

Use the four-frame queue and incremental stereo transform for the next implementation phase. The longest measured hop took 894 service slots. At most 96 slots may be deferred, leaving 34 of the 1024 slots available. The direct whole-hop control failed all 84 cells. At 96 kHz/64 frames it peaked at 688.167 µs single and 1354.333 µs paired.

The saved direct probe and the buffered probe each passed three paced trials of 84 cells and a separate paced conversion control. Times below are the largest per-cell p99 and maximum across the three sliced trials. All times are µs. The buffered harness also measures the first period before any grid adjustment and includes delayed boundaries in the timed work.

| Rate and workload | Direct p99 | Buffered p99 | Direct maximum | Buffered maximum | Maximum allowed |
|---|---:|---:|---:|---:|---:|
| 44.1 kHz, 1 frame, single | 1.333 | 0.375 | 3.500 | 5.542 | 7.937 |
| 48 kHz, 1 frame, single | 1.000 | 0.375 | 1.917 | 4.542 | 7.292 |
| 96 kHz, 1 frame, single | 0.666 | 0.292 | 3.375 | 0.750 | 3.646 |
| 96 kHz, 64 frames, single | 46.417 | 47.458 | 56.458 | 54.125 | 233.333 |
| 96 kHz, 64 frames, pair | 92.708 | 93.750 | 102.041 | 102.500 | 466.667 |

The buffered trials covered 1,060,416 timed calls, including 141,402 one-frame calls. Every one-frame call in these splits exchanged queued audio with zero conversions. No fragment missed its deadline and no period finished late. Worst single and paired calls across all sizes used 24.44% and 27.60% of their deadlines. The converter impulse peaks moved from 77, 78 and 127 to 81, 82 and 131 frames at 44.1, 48 and 96 kHz respectively. All 72,231 compared host frames across those rates matched exactly after alignment.

The earlier 8.500 µs single-frame peak at 44.1 kHz remains unexplained. The new design removes conversion work from isolated one-frame calls and reduced their p99 at each rate. Maximum times increased at 44.1 and 48 kHz in this comparison. Both of those buffered peaks were later calls with zero conversions and no detected context switch. These measurements do not establish the cause of the old failure. Keep the original evidence open for review in T066 and T075. No timing tolerance changed. T019 establishes feasibility only.

Local evidence under `artifacts/probe/` includes `first-paced.json`, `before-buffer-1797478101929894000/` with the previous failures and saved binary, and `schedule-1797478883770859000/` with the new raw trials, summary and `comparison.json`.

## T066 production timing failure, December 17

The packaged arm64 Release binary failed its first paced split on the designated
Mac. Retain the unmodified trace and its SHA-256 in
`artifacts/mac/fragments/first.csv`, `first.log` and `first.json`. The plug-in
hash matches the fast and host profiles in `artifacts/mac/packaged/validation.json`.
No callback guard or sanitizer was linked into the benchmark. Each 64-frame
period sent a 1-frame call followed by 63 frames at 96 kHz in stereo Spectral,
standard quality, one instance. Wall time spans process entry through return.
The first 10 seconds count toward absolute peaks and misses. The next 60
seconds provide the measured p99. The pacer recorded 298 late periods out of
105,000. A late period also includes host-side preparation and wake jitter.

| Frames | p99 µs | Limit µs | Peak µs | Limit µs | Deadline misses | After warm-up |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 7.250 | 2.083 | 34.458 | 3.646 | 66 | 53 |
| 63 | 595.917 | 131.250 | 682.584 | 229.688 | 140 | 104 |

All 2,137 calls of 63 frames taking over 200 µs occurred in periods numbered
47 modulo 48 starting at zero. That is the 1,024-frame internal hop at the
32 kHz processing rate. Other 63-frame calls peaked at 49.875 µs. Inspect the
two consecutive STFT Buffer calls in `src/dsp/Spectral.cpp` and integrate
bounded incremental work from the T019 experiment while retaining exact
bank, phase and gate semantics. The 1-frame cost requires a separate check.
Profile the 512 logarithms in `Runtime::describe` and the display copy made
even when the editor is closed. Test caching the visual bins and keeping
status and automation handoff current independently. The trace alone cannot
attribute the short-call cost to any one function.

Keep T066 open. Verify audio, latency and state again before repeating this
split, all remaining splits, the serial pair and native stress. Use a new
output prefix for every run. Example from the repository root on the Mac
with a newly built Release bundle and fresh directory:

```sh
cmake --build build --target benchmark_host Cumulus --config Release
run=$(mktemp -d "$PWD/artifacts/t066.XXXXXX")
build/benchmark_host build/scan/Cumulus.vst3 96000 1 1 "$run/trial.csv" >"$run/trial.log" 2>&1
python3 tools/host/fragments.py "$run/trial" build/scan/Cumulus.vst3/Contents/MacOS/Cumulus 96000 1 1
```

## T066 incremental Spectral rerun, December 17

**Fail at 96 kHz, 1 + 63 frames, one instance.** The 63-frame call passed
both limits. The one-frame call passed p99 but exceeded the peak limit and
missed two deadlines. All 105,000 nominal periods finished on time. A period
can finish on time even if its first fragment overruns.

The production worker now spreads each stereo transform across core samples
within its 1,024-frame hop. It caches the 512 display levels, preserves the
random stream and keeps the previous bank readable until the new one is
ready. Saving during a hop pins the input and parameters needed to finish
the bank outside the process call. Short calls that only enqueue audio
carry meter peaks forward. The reported delay remains 384 frames at 96 kHz.

The original trace above and all three attempts below remain separate.
Paths for the attempts are relative to `artifacts/mac/t066/`.

* `incremental/trial.json` failed with p99 of 2.250 and 135.875 µs and
  five one-frame misses. The next build paced work at the core rate and
  skipped empty event queues and redundant display updates.
* `core-clock/trial.csv` failed trace validation. The timer reported zero
  elapsed nanoseconds for 121 calls. No samples were removed or repaired.
* `bounded-clock/trial.json` reports a fresh run of the same plug-in as
  `core-clock`, SHA-256
  `6111d6302d9b959193674339c34e5764f325004cf495108eb7508cca0ea44c05`.
  The host recorded both Mach ticks per call. The validator recomputed
  `ceil((end − start + 1) × 125 / 3)` ns, charging an extra tick to every
  call. All 415 same-tick calls counted as 42 ns. The timing limits and
  the 10-second warm-up and 60-second measurement windows stayed fixed.

| Frames | p99 µs (% of deadline) | p99 limit µs | Peak µs (% of deadline) | Peak limit µs | Deadline µs | Misses | Measured peak µs |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 0.542 (5.20%) | 2.083 | 18.417 (176.80%) | 3.646 | 10.417 | 2 | 9.042 |
| 63 | 60.167 (9.17%) | 131.250 | 72.500 (11.05%) | 229.688 | 656.250 | 0 | 72.500 |

Calls 0 and 12 took 18.417 and 11.042 µs respectively. Both count toward
the absolute limits. During the measured minute 55 one-frame calls still
exceeded 35% of their deadline. Of these, 37 carried Position, 17 carried
Freeze and one carried neither. See `bounded-clock/one-frame-events.json`.
These associations do not identify the cause. Profile cold mode setup,
the first queued work, parameter publication, display copies and Freeze
capture separately. Use a diagnostic build for attribution, then time an
uninstrumented Release build with the same cold start and events.

The exact timed bundle passed the SDK validator (47 tests) and ten module
checks in `bounded-clock/`. All 40 CTests passed in `final-ctest.log`.
All 72 state CRC and random stream pairs matched the previous engine in
`original.txt` and `sliced3.txt`. All four Spectral quality fixtures had zero
relative error and 104 compatibility replays passed in `compat3.log`.
Separate Mac sanitizer and callback checks passed in `diagnostics/`.
The fast profile rebuilt the module and passed 19 checks in
`artifacts/20261217-094202-419860d1/`. Its binary hash differs, so the
timing evidence applies only to the saved bundle in `bounded-clock/`.

T066 remains open. This failure stopped the run before the other splits,
rates, serial pairs and 30-minute C6 stress test. No baseline was adopted.

## T066 event and cold-start profiling, December 17

Use a separate Mac build for attribution. The probe records stage boundaries
in a fixed array on each processor and writes them to standard error on
teardown. Stage times include probe overhead. The diagnostic summaries never
score a build. Use one instance so each row maps to one host call.

```sh
cmake -S . -B build/profile -DCMAKE_BUILD_TYPE=Release -DCUMULUS_EVENT_PROFILE=ON -DSMTG_CREATE_MODULE_INFO=OFF
cmake --build build/profile --target Cumulus --parallel 12
run=$(mktemp -d "$PWD/artifacts/profile.XXXXXX")
for split in 1 63; do
    t="$run/diag-$split"
    build/benchmark_host build/profile/scan/Cumulus.vst3 96000 "$split" 1 "$t.csv" >"$t.log" 2>"$t-stages.csv"
    python3 tools/host/event_profile.py "$t" >"$t.json"
done
```

The original one-frame trace put 10.083 µs in display publication on call
0. Call 12 first mixed the delayed input at frame 384 and spent 15.333 µs
in the audio path. For the 1 + 63 split, every one-frame Freeze event
releases a capture. Reversing the order puts the capture itself in the
one-frame call. This exposed a median 6.479 µs inside the hold operation.

Setup now touches the Mac bundle's code and constant pages and publishes
the initial display. A pristine mode change uses the initialized readers.
One-frame queues with one point per lane dispatch directly in the same
order as the interpolating scheduler. If a state reader has a pin, edits
publish to another slot. Otherwise the processor can update the current
descriptor exclusively. Spectral processing prepares a sealed snapshot
when servicing longer blocks. Freeze takes ownership only if the hop
revision still matches after draining queued samples. Otherwise it takes
a synchronous snapshot. No new render, preroll, delay or clock exclusion
was introduced.

Local profiles are in `artifacts/mac/t066/events/`. The initial trace
used 105,000 periods. The reverse and follow-up diagnostics used 30,000
periods each. In 12 fresh 24-period launches per build (`cold0/` and
`cold5/`), median call 0 went from 9.209 to 3.042 µs and median call 12
from 5.126 to 0.417 µs. The new worst cold call was 3.750 µs with probes.
The scored benchmark below uses the original 105,000 periods.

| One-frame event | Initial median µs | Final median µs | Initial / final sample count |
|---|---:|---:|---:|
| Position, 1 + 63 | 2.834 | 1.500 | 209 / 59 |
| Freeze release, 1 + 63 | 2.959 | 1.563 | 70 / 20 |
| Freeze capture, 63 + 1 | 8.688 | 2.001 | 20 / 20 |

See `before.json`, `reverse-before.json`, `after-1.json` and
`after-63.json`. These are diagnostic host durations. The first call,
which combines multiple lanes and a mode switch, is reported separately.

## T066 Release rerun after event profiling

**Fail on the one-frame maximum.** This run used the original 96 kHz,
one-instance stereo Spectral workload in standard quality. The Mac Release
module had event profiling, native tracing and sanitizers disabled.
The signed test bundle, benchmark executable, log, CSV, JSON and event
breakdown are in `artifacts/mac/t066/events-96k-single/`. Binary SHA-256
is `91b1ea3460bcc488d48a875d987e0dd27dd045310daf23e4bf45c11fcf980afa`.

| Frames | p99 µs (% of deadline) | p99 limit µs | Peak µs (% of deadline) | Peak limit µs | Cold µs | Measured peak µs | Misses |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 0.542 (5.20%) | 2.083 | 9.125 (87.60%) | 3.646 | 1.417 | 4.250 | 0 |
| 63 | 60.042 (9.15%) | 131.250 | 77.459 (11.80%) | 229.688 | 4.250 | 77.459 | 0 |

Zero late periods and zero missed deadlines. The first delayed blend took
0.292 µs. The one-frame peak count fell from 66 to 6 over the whole trace
and from 55 to 3 during the measured minute. The 63-frame peak increased
from 72.500 to 77.459 µs and remained under budget.

| One-frame call | Event | Duration µs | Interval |
|---:|---|---:|---|
| 1256 | None | 3.917 | Warm-up |
| 8318 | Freeze release | 4.375 | Warm-up |
| 24048 | Position | 9.125 | Warm-up |
| 69114 | None | 3.667 | Measured |
| 87124 | None | 3.750 | Measured |
| 124248 | Position | 4.250 | Measured |

The trace retains all cold and same-tick calls using the previous
conservative rounding rule. No budget changed. These wall-clock samples
cannot distinguish a scheduling interruption from a slow code path.
T066 stays open before the remaining splits, rates, pairs and C6 stress.

Regression evidence in `artifacts/mac/t066/events/` includes 40 passing
CTests (`ctest5.log`), 104 compatibility replays (`compat5.log`), all 72
pre-existing state CRC and RNG observations (`snapshot5.txt`) and zero
relative error for all four Spectral quality fixtures (`voices.log`).
The new tests cover immediate one-frame status and malformed offsets,
reader-pinned state edits, pool recovery, and prepared versus synchronous
capture at and across hop boundaries. Separate Address/UndefinedBehavior
and ThreadSanitizer runs and callback checks passed in `diagnostics/`.
The saved timed bundle passed 47 SDK validator tests and ten module checks
in `events-96k-single/validator.log` and `events-96k-single/checks.log`.
The fast profile passed 19 checks in `artifacts/20261217-100137-841052d0/`.
It rebuilt the plug-in and produced a different binary hash. Only the
archived bundle in `events-96k-single/` carries the timing result above.

### Residual peaks

The separate `events/context-host.cpp` diagnostic sampled process-wide
`getrusage` counters immediately outside the one-frame timing interval
against the same saved plug-in. It recorded no voluntary or involuntary
context switches and no minor or major faults across 105,000 one-frame
calls. Fourteen durations exceeded 3.646 µs in this diagnostic. Thirteen
carried no edits. See `events/context-summary.json` and
`events/context.csv.observations`. The additional system calls change
the workload. This run cannot replace the Release result or attribute the
six original peaks. Interrupts without context switches remain invisible.

For the next investigation, compare a minimal pass-through VST3 under
the identical pacer with the queued audio path, and correlate outliers
with a separate system scheduling trace. Keep control and instrumented
results out of qualification. Do not subtract their durations from the
public process measurements.

## T066 pass-through control and scheduling trace

The private PassThrough VST3 copies both channels through the same 384-frame
delay. It accepts the same host calls and ignores the musical edits. Its
private class IDs differ from Cumulus. Only the class name matches the
benchmark lookup. Build with `cmake --build build --target PassThrough`.
Keep this test bundle outside all scan paths.

The control and all three Release trials used the same benchmark executable
(SHA-256 `94aa210e7738054bba1e68dea05ddb319b98dfc63addd45951be957a47883af5`),
96 kHz, one instance, 1 + 63 frames, 105,000 paced periods and identical
host audio and event schedules. All peaks include the first ten seconds.
The p99 window covers the following 60 seconds. No control duration was
subtracted. Local artifacts below are relative to `artifacts/mac/t066/`.

The separate 18-second Instruments System Trace used the previous
`events-96k-single` module. The diagnostic host in `tools/host/TraceHost.cpp`
emits Mach time signposts outside the loop. Export the single-process
thread-state and os-signpost-arg tables to `control/schedule.xml`, then run
`python3 tools/host/correlate.py artifacts/mac/t066/control`. The 32
exported clock anchors bounded the offset to a 252 ns interval. The join
expands the call interval by the clock uncertainty. All 27,000 one-frame
calls fell entirely within Running spans. Calls 9996, 13348, 34934 and
43292 took 3.792, 4.542, 3.750 and 4.917 µs respectively, all on CPU 0
(P core) without edits. No recorded scheduling transition overlapped these
peaks. The trace cannot identify a cache stall or exclude all interrupts,
and does not describe the earlier untraced calls. See `control/cpu.trace`,
`control/trace.csv` and `control/correlation.json`.

The first revision mixes each wet frame with the already stored original
when the converter finishes. Its destination is more than four frames
ahead, so queued calls return a completed sample at the original latency.
The second revision also defers the dry write and insertion ramp to ordered
job service and directly queues short, enabled, unedited input when there
is capacity. Both revisions passed 40 CTests and 104 compatibility replays.
The new module regression compares stereo output sample for sample against
64-frame blocks at all three rates with 1 + 63, 63 + 1 and repeated single
frames through bypass, Freeze and blend changes.

| Trial | 1-frame p99 / peak µs | 63-frame p99 / peak µs | 1-frame peak violations |
|---|---:|---:|---:|
| Limits | 2.083 / 3.646 | 131.250 / 229.688 | 0 |
| Pass-through control | 0.250 / 2.375 | 0.584 / 5.084 | 0 |
| Previous Release | 0.542 / 9.125 | 60.042 / 77.459 | 6 |
| Mix at converter completion | 0.542 / 6.084 | 60.542 / 72.667 | 10 |
| Ordered queue service | 0.542 / 5.542 | 60.250 / 70.292 | 3 |
| Corrected startup | 0.417 / 4.084 | 60.334 / 70.292 | 6 |

**T066 failed.** Each trial had zero deadline misses and zero late periods.
For ordered queue service before the startup fix, one-frame p99 and peak consumed 5.20% and 53.20% of the actual
deadline. The 63-frame results consumed 9.18% and 10.71%. The cold
one-frame call took 2.334 µs. The three remaining violations came after
warm-up on unedited calls 61016, 148014 and 149510 at 4.000, 3.750 and
5.542 µs. Peak Position and Freeze calls took 2.792 and 3.209 µs.
One run per build does not establish a reproducible reduction in tail
latency. Keep the earlier failures open. The control does not qualify
the plug-in. No other cells or C6 stress were scored after this failure.

See `control/control.json`, `ready-96k-single/trial.json` and
`queue-96k-single/trial.json`. The last binary has SHA-256
`523f1623391cd4b2cda2d343ec9626c27a3ab2bbf4e6417f698eb93bcce47244`.
Its SDK validator passed 47 tests. For further attribution, collect
processor counters on the final queued path and compare cycle and cache
miss distributions against the control before changing the DSP again.

### Corrected startup rerun

AddressSanitizer detected a read in padding after a lookup table during
setup in the ordered queue build. See `queue-96k-single/diagnostics/address.log`.
Setup now touches only the executable section and valid mix table endpoints.
All sanitizer and callback checks passed in `control/checks/`, along with
40 CTests, 104 compatibility replays and 47 SDK validator tests.

The final scored binary in `startup-96k-single/` has SHA-256
`ae566fa78a9c57a1e6b9b723b65ec766f1c9f635aef0e086f4d28f4e9b839903`.
The 1-frame p99 and maximum consumed 4.00% and 39.21% of the deadline.
The 63-frame results consumed 9.19% and 10.71%. Cold entry took 2.209 µs.
Calls 610, 1464 and 2418 exceeded the peak budget during warm-up. Calls
31086, 88348 and 98196 exceeded it in the measured minute. Only 98196
carried an edit (Position, 4.042 µs). The scheduling trace was a different
run, so these six peaks remain unattributed. No timing limits changed.


## T066 CPU cycles and L1 data cache, December 17

Use Instruments CPU Counters with Guided → L1D Cache Metrics (EL0).
Run the 18-second diagnostic trace_host at 96000 1 1 against PassThrough,
the corrected startup build, the compact queue build and the direct display
build separately. The saved template and matching traces are under
`artifacts/mac/t066/counters/`. To regenerate the summaries from that directory:

```sh
for name in control queued compact direct; do
    xcrun xctrace export --input "$name.trace" \
        --xpath '/trace-toc/run[@number="1"]/data/table[@schema="MetricAggregationForProcess"]' \
        --output "$name.xml"
done
python3 ../../../../tools/host/counters.py control.xml queued.xml compact.xml direct.xml
```

Use only precise 1 ms process buckets, excluding overlapping rollups and a
second at each edge for launch and CSV output. Percentiles are over observed
buckets. These measurements include host work and both sides of the split.
They cannot attribute a specific one-frame outlier to cache misses. No
counter data enters the timing scorer.

The queue now stores render controls and a Freeze bit without copying bank
metadata. Immediate service reads the active controls by reference. Unedited
queued fragments use a separate loop and the scheduler keeps its flags near
the queue. Automation tests compare exact samples in all modes at all rates,
including repeated single frames and partially filled queues.

The compact build still had seven one-frame violations, including 3.917 µs
at cold entry and 4.292 µs at Position edit 40080. Five had no edit. The
next build fills a reserved display slot directly, avoiding an extra copy
of the waveform and voice markers. The ownership test checks that reused
slots clear fields from previous modes.

### Diagnostic counters

Values are mean / p99 per observed millisecond. Load and store misses
count speculative L1D events. See `counters/comparison.json` for medians.

| Build | Observed ms | CPU cycles | Load misses | Store misses |
|---|---:|---:|---:|---:|
| Pass-through | 16051 | 2453 / 6682 | 292 / 607 | 252 / 469 |
| Corrected startup | 16042 | 51624 / 157875 | 1877 / 5014 | 1483 / 4787 |
| Compact queue | 16035 | 51014 / 153412 | 1867 / 6133 | 1478 / 6778 |
| Direct display | 16040 | 52142 / 154461 | 1810 / 4444 | 1316 / 5101 |

Compared with corrected startup, direct display averaged 3.6% fewer load
misses and 11.2% fewer store misses. Mean cycles increased 1.0% and p99
store misses rose 6.6%. One trace per binary cannot establish a repeatable
CPU improvement or a causal link to wall-clock peaks.

### Uninstrumented Release timing

The same benchmark host and scorer ran 105,000 periods per trial at 96 kHz,
one Spectral instance, quality 0. The measured minute follows 10 seconds
of warm-up. All calls count for the maximum, including cold entry. Times
are in microseconds. The single-instance limits remain 20% and 35% of
each actual fragment deadline.

| Build | 1-frame p99 / max | 63-frame p99 / max | 1-frame peak violations |
|---|---:|---:|---:|
| Limits | 2.083 / 3.646 | 131.250 / 229.688 | 0 |
| Corrected startup | 0.417 / 4.084 | 60.334 / 70.292 | 6 |
| Compact queue | 0.459 / 4.292 | 60.000 / 82.292 | 7 |
| Direct display | 0.334 / 4.542 | 59.875 / 68.792 | 2 |

**T066 remains blocked.** Both new builds had zero deadline misses and
zero late periods. On direct display, call 0 (initial automation) consumed
43.60% of the one-frame deadline. Call 65130 (Position) took 3.709 µs,
35.61% of the deadline. All 104,720 unedited one-frame calls were at or
below 3.167 µs. The 70 Freeze calls peaked at 2.375 µs. Investigate
cold multi-lane dispatch and single-lane state and display publication
separately with event profiling. The aggregate counter trace does not
locate either peak. No other qualification cells or C6 stress were scored.

See `compact-96k-single/trial.json` and `direct-96k-single/trial.json`
under `artifacts/mac/t066/`. The direct display binary SHA-256 is
`ceef53fa8e83fed1347f709a6356aa36f47ac7484fce2149ee9e3dd9613328d8`.
Both builds passed 40 CTests, 104 compatibility replays and 47 SDK tests.

## T066 cold entry and Position edits, December 17

The instrumented `build/profile` module used the existing diagnostic
host in `artifacts/mac/t066/events/diag`. Each build had 24 fresh process
launches of 24 periods each, plus one 30,000-period run with 59 subsequent
one-frame Position edits. Use `tools/host/event_profile.py` on the CSV
prefixes under `artifacts/mac/t066/edit-profile/{before,bins}/`.
Stage timings include probe overhead and are diagnostic only.

| Median timing in µs | Direct display | Cached spectral bins and sparse dispatch |
|---|---:|---:|
| Cold host call | 3.230 | 1.146 |
| Cold automation queues | 0.791 | 0.312 |
| Cold display and status | 0.708 | 0.125 |
| Position host call | 1.584 | 0.917 |
| Position display and status | 0.375 | 0.083 |

The worst diagnostic cold call changed from 3.917 to 2.834 µs. The
worst subsequent Position call changed from 2.500 to 1.709 µs. Separate
processes and changes in entry time limit attribution to individual edits.

Each reserved display slot remembers the spectral plane it holds. The
display version changes at plane completion, reset and restore. Capture
revision still changes at hop start. Position, selection, mask and control
metadata update on every edited call. Time modes invalidate the slot tag.
One-frame automation visits only occupied lanes in scheduler order, then
resolves transitions before directly queuing input if there is space.
Pinned save readers retain the existing publication fallback.

### Scored Mac Release builds

All times below are µs. Each 96 kHz 1 + 63 single-instance trial used the
same benchmark host (SHA-256
`94aa210e7738054bba1e68dea05ddb319b98dfc63addd45951be957a47883af5`),
standard Spectral quality and the unchanged `tools/host/fragments.py`.
Count 105,000 periods including 10 s of warm-up and 60 s measured.
Cold and warm-up peaks count. Position maxima exclude the first call,
which also sets mode, blend, density, feedback and reverb.

| Build | Cold | Position max | 1-frame p99 / max | 63-frame p99 / max | Peak violations |
|---|---:|---:|---:|---:|---:|
| Limits | 3.646 | 3.646 | 2.083 / 3.646 | 131.250 / 229.688 | 0 |
| Direct display | 4.542 | 3.709 | 0.334 / 4.542 | 59.875 / 68.792 | 2 |
| Cached bins and sparse dispatch | 1.209 | 4.250 | 0.417 / 4.875 | 59.625 / 70.792 | 12 |
| Inlined queue loop | 2.000 | 3.417 | 0.459 / 3.542 | 59.125 / 85.959 | 0 |

The first revision failed on nine unedited calls and three Position edits.
The Release disassembly still showed calls into a shared frame helper.
The second revision inlines that helper in separate queued and processing
loops. It places the pending command near the current controls and queue.
Its worst one-frame time used 34.00% of the deadline, including warm-up.
The worst measured-minute time was 3.500 µs. All 209 subsequent Position
edits and 70 Freeze edits passed. No deadlines or periods were missed.

The single-instance cell passed with only 0.104 µs peak margin. These
individual trials cannot establish repeatability or clear prior failures.
See `artifacts/mac/t066/edits-96k-single/` and
`artifacts/mac/t066/inline-96k-single/` for the respective bundles,
`trial.json`, raw CSV, logs and `events.json`. Additional fragment cells
use subfolders named by rate, first fragment size and instance count.
The final binary SHA-256 is
`520fbbd2ef3408c9b25e800c7a62e60775acffeea909893c5283089d5b149aa4`.

### T066 Mac real-time fragment sweep

The inlined build passed each of the 42 real-time split cells. For each
rate, the first fragment was 1, 2, 4, 8, 16, 32 or 63 frames, with one
instance and a serial pair. Each period contributed two timed intervals.
A pair is measured together. Across 5,760,580 intervals there were zero
deadline misses and zero late periods. Neither the timing source nor the
headroom limits changed.

| Rate | Cells passed | Timed intervals | Highest p99 as % of its limit | Highest peak as % of its limit |
|---|---:|---:|---:|---:|
| 44.1 kHz | 14/14 | 1,350,580 | 51.34% | 49.55% |
| 48 kHz | 14/14 | 1,470,000 | 47.56% | 58.29% |
| 96 kHz | 14/14 | 2,940,000 | 59.75% | 97.15% |

The maximum p99 fraction occurred on the 96 kHz single-instance
8-frame callback (9.959 µs out of 16.667 µs). Peak margin was smallest
at 96 kHz on the single-instance 1 + 63 split. The reverse 63 + 1
split peaked at 3.042 µs on its one-frame side. The serial pair's
one-frame peaks were 4.709 µs and 2.750 µs respectively, both within
7.292 µs.

The 84 per-side results in `inline-96k-single/sweep.csv` were recomputed
from raw ticks and compared with every saved JSON report and binary hash.
Recheck from the repository root with
`PYTHONPATH=. python3 artifacts/mac/t066/edit-profile/audit.py`.
To score a new cell in a fresh output directory, use the following
commands with the absolute paths and rate, split and instance count set
in the environment. Keep every previous result.

```sh
"$host" "$bundle" "$rate" "$split" "$instances" "$out/trial.csv" > "$out/trial.log"
python3 tools/host/fragments.py "$out/trial" "$bundle/Contents/MacOS/Cumulus" "$rate" "$split" "$instances"
```

This is one sweep of the Mac Release Spectral fragment workload. The
nominal matrix, offline fragment throughput, 30-minute C6 workloads in
the harness and DAW, and reviewed baselines remain separate. Keep T066
open for the remaining workload implementation and coverage.

The final build passed 40 CTests, 47 SDK validator tests and 104
compatibility replays. Both sanitizer runs passed all 12 selected tests
and the callback/ownership subset passed 4/4. See the logs in
`inline-96k-single/` and `inline-96k-single/checks/`. Diagnostic builds
ran after timing. No diagnostic module was used for scoring.

## T066 Mac C6 stress and native telemetry

Both 30-minute runs used 96 kHz, 64 frames, and Release Cumulus
`520fbbd2ef3408c9b25e800c7a62e60775acffeea909893c5283089d5b149aa4`.
All evidence paths below are relative to `artifacts/mac/t066/c6/`.
Use fresh output folders. Run the two commands separately on the Mac
after building Release Cumulus, benchmark_host and C6Tag and preparing
the P/H/T fixtures. The native run needs a graphical session and changes
the device temporarily. It plays at reduced track gain.

```sh
python3 tools/host/c6.py artifacts/mac/t066/c6/stress02
python3 tools/host/c6_native.py artifacts/mac/t066/c6/native30b 1800
```

### Harness timing passed

The host looped independent offsets of the 32 kHz fixtures, holding each
sample for three 96 kHz frames. It supplied 64 points per block per lane,
including bursts and repeated discrete states. The two instances shared
mode, quality and bypass schedules. Native views attached to offscreen
windows alternated open/closed every five seconds. There were 180 opens,
180 closes, 90 UI stalls, 90 quality changes and 3,600 component saves.
A watchdog checked both threads. The plug-in had no timing hooks.

The host stored entry, midpoint, exit and period deadline ticks in
`stress01/ticks.bin`. Each interval charges an extra tick and rounds up.
P99 excludes the first ten seconds. Peaks, misses and late periods include
every call. Times in µs from `stress01/timing.json` follow.

| Calls | Cold | p99 | p99 limit | Maximum | Peak limit | Peak block |
|---|---:|---:|---:|---:|---:|---:|
| First | 9.459 | 67.875 | 133.333 | 154.959 | 233.333 | 82500 |
| Second | 7.084 | 67.584 | 133.333 | 139.459 | 233.333 | 7831 |
| Serial pair | 16.500 | 131.875 | 266.667 | 259.292 | 466.667 | 2527500 |

Across 2,700,000 periods there were zero deadline misses and zero late
periods. Closed host physical footprint changed by −32,648 bytes. This
process-level observation cannot establish per-instance private growth.
The harness verified 384 reported latency samples. Separate measured
latency agreement and the remaining matrix still require evidence.

### Native OpenStudio qualification blocked

The initial direct-track pilot stopped early. The disposable project pilot
and full session used the project transport. The full run recorded 8,686
telemetry snapshots plus start/end debug snapshots over 1,800.099 seconds.
The callback counter advanced by 2,700,169. Reported device and host xrun
deltas were zero. The driver-only counter was unsupported. The actual
device read 96 kHz/64 stereo and returned to 44.1 kHz/16. The host logged
512 as the preparation size for the effects. The tag insert observed
64-frame callbacks. Per-effect delivered sizes were not traced.

Two Cumulus tracks used P/H/T offsets, automation curves, preset changes
for quality, and editor churn. All 360 pairs of host saves passed component
CRC checks and contained distinct held captures. They covered all modes
and qualities. The native script paused telemetry consumption periodically.
It cannot prove that every editor paint or lane event reached the module.

C6Tag decoded frame numbers on a separate monitor track and silenced
its output. Its longest consecutive sequence started at frame 1,535 and
covered 172,905,985 frames, including the entire measured transport window.
Initial tag errors preceded that window. This checks playback continuity
on the monitor only. It cannot rule out gaps on the effects or hardware.

OpenStudio recorded 697 and 652 plug-in busy skips on the Cumulus tracks,
zero on the monitor. No cause or audible impact was established. The host
reported `not_collected_in_this_build` for callback timing. Zero scheduled
track batches make the track deadline counter inconclusive. Keep T066
open. Investigate busy skips by sampling the per-track counters around
saves, editor operations and quality changes separately. Obtain callback
durations from a timing-capable native host before claiming a deadline pass.
See `native30/native.json`, `native30/c6.json`, `native30/c6.log`,
`native30/c6-host.log`, `native30/states/` and `native30/samples/`.

### T066 native save investigation

Run a short diagnostic in a fresh folder with the staged Release bundle.

```sh
python3 tools/host/c6_native.py artifacts/mac/t066/c6/windows01 42 --diagnose
```

The regular telemetry feed has no per-track rows. This diagnostic takes
full debug snapshots around each editor open, editor close request,
quality restore and paired state read. It attributes counter changes to
the interval between snapshots and reconciles gaps against the same
start and end counters. These measurements include host work. They cannot
establish lock ownership, audible impact or callback duration. Diagnostic
runs never qualify.

In `artifacts/mac/t066/c6/windows01/native.json`, all 19 skips on each
effect fell within the nine paired state reads. No skips occurred on the
monitor or elsewhere across 63,034 callbacks. The interval for a 64-frame
block at 96 kHz is 666.67 µs. On this Mac, encoding and comparing the
130,982-byte `time-0-0.good` fixture 500 times averaged 699.757 µs per
iteration with the bitwise CRC. Using the ARM CRC-32 instructions reduced
that to 18.610 µs. See `save.cpp`, `save-before.log` and `save-after.log`
in the C6 artifact directory. This isolated test excludes the VST stream
write and the host's own serialization. The wire format is unchanged.

The same 42-second diagnostic with the accelerated codec recorded seven
skips on each effect across 63,233 callbacks. Again all skips fell within
the nine save windows. Both runs restored the device, reported zero host
and device xrun deltas, and retained nine independent pairs with valid
component CRCs. See `windows02/native.json` and both `identity.json` files.
These short runs do not establish a stable reduction or explain the
residual skips. OpenStudio still reported `not_collected_in_this_build`.
A host with callback timing and observations of the busy interval around
state serialization is needed to distinguish host and plug-in work.
Keep the 30-minute failures and repeat qualification on the final binary.

### T066 OpenStudio callback lock and timing

OpenStudio 0.1.09 uses the same per-processor lock in two places.
[State serialization](https://github.com/sdevil7th/OpenStudio/blob/ecb2a1f70fb084f43ecb71ff70054ba2e5e0f8a2/Source/AudioEngine.cpp#L3505-L3532)
holds it through JUCE's entire VST3 `getStateInformation` call. The
[track FX loop](https://github.com/sdevil7th/OpenStudio/blob/ecb2a1f70fb084f43ecb71ff70054ba2e5e0f8a2/Source/TrackProcessor.cpp#L4892-L4929)
tries it without waiting. Failure increments `pluginBusySkipCount` and
can substitute a dry block. The device callback can still finish on time.
The graph ownership lock has already been released. The outer Base64
conversion of the completed host state happens after the processor unlock.
JUCE encodes the component into XML **inside** the lock. The installed
arm64 binary showed the same lock boundaries (see `host-save.txt`).

#### Control on the installed host

All evidence below is under `artifacts/mac/t066/c6/`. The `copy01` run
deliberately saved C6Tag during playback. Its state writer copied a
prepared buffer with a sequence number, without any Cumulus codec or DSP.
The harness matched the returned bytes to write timings by sequence
number. Initial read 0 preceded the 120 requested reads.

| State bytes | Reads | Mean stream write µs | Maximum µs | Monitor busy skips |
|---:|---:|---:|---:|---:|
| 97 | 40 | 0.851 | 5.958 | 0 |
| 130982 | 40 | 5.829 | 9.208 | 53 |
| 261766 | 40 | 10.459 | 55.083 | 104 |

All 157 monitor skips fell in the synthetic save windows. The tag sequence
broke while host and device xrun deltas stayed zero. The effects skipped
9 and 8 blocks only during their own seven paired saves. This control
intentionally interferes with monitoring and cannot verify continuity.

#### Callback observations

The [build option](https://github.com/sdevil7th/OpenStudio/blob/ecb2a1f70fb084f43ecb71ff70054ba2e5e0f8a2/CMakeLists.txt#L66)
is off in the installed app's `Contents/Resources/OpenStudio.build-policy.json`.
The [host removes timing fields](https://github.com/sdevil7th/OpenStudio/blob/ecb2a1f70fb084f43ecb71ff70054ba2e5e0f8a2/Source/AudioEngine.cpp#L79-L98)
in that build. No runtime switch can restore them.

The separate arm64 build in `timing01` used the same tagged commit and
packaged frontend. Its binary differs from the installed universal Release,
which reports a dirty source tree. The local build also enabled ARA
diagnostics and hang monitoring and lacked ONNX Runtime. Both builds'
policies and executable hashes are in the run identities. Never substitute
this diagnostic host for the designated release host.

At 96 kHz/64 over 42.05 s, 63,079 callbacks advanced with zero new
deadline misses and zero new arrival gaps. The ending rolling histogram
covered 13,544 callbacks in ten one-second buckets including a partial
bucket. Its p99 upper bin edge was 80 µs (5 µs bins, no overflow). The
device-session maximum was 164.75 µs. Neither value is a full-run plug-in
percentile. The effect tracks skipped 11 and 7 blocks during saves.
The independent monitor remained continuous. Track batches were zero.

#### Time inside the callback lock

`state01` repeats the 42-second journey with timers in the local JUCE
wrapper. The probe buffers observations until destruction. Its 18 held
payload sizes matched the CRC-verified states. There were 10 and 11 busy
skips, all in paired saves. Neither track skipped outside those windows.
Callback deadline misses and arrival gap deltas were both zero.

| Stage in getStateInformation | Mean µs per held state |
|---|---:|
| Cumulus component getState including stream write | 72.551 |
| Copy and encode component bytes into a JUCE XML element | 161.097 |
| Serialize the complete XML to binary | 428.109 |
| Remaining measured work including controller and parameters | 18.125 |
| Total measured inside the lock | 679.882 |

Together, component packaging and XML serialization accounted for 86.7%
of measured time. Ten calls exceeded 666.667 µs. This is a lower bound
on lock duration because it excludes local destructors and the enclosing
lock operations. Even a shorter call can overlap an audio callback. The
four Spectral component calls themselves took 165–304 µs, compared with
8–45 µs for the other modes. The isolated codec average does not bound
the cost of a real save.

A host fix should keep the state snapshot and parameter flush synchronized,
then encode private copies and serialize XML after releasing the processor
lock. Simply removing the lock risks overlapping the host's zero-frame
parameter flush with real processing. Such a change needs host review,
state and automation replay, a repeat of the copy control and fresh C6
qualification. No installed app or Cumulus wire format was changed.

#### Reproduction on this Mac

Use new result paths for each run. Build the staged Release plug-in and
fixtures first. The control intentionally interrupts tag playback. The
diagnostic host uses the installed frontend in a separate workspace build.

```sh
cmake --build build --target C6Tag
python3 tools/host/c6_native.py artifacts/mac/t066/c6/copy02 32 --copy-control
git clone --depth 1 --branch v0.1.09 https://github.com/sdevil7th/OpenStudio.git .cache/OpenStudio-0.1.09
test "$(git -C .cache/OpenStudio-0.1.09 rev-parse HEAD)" = ecb2a1f70fb084f43ecb71ff70054ba2e5e0f8a2 || exit 1
cp -R /Applications/OpenStudio.app/Contents/Resources/webui .cache/OpenStudio-0.1.09/frontend/dist
cmake -S .cache/OpenStudio-0.1.09 -B build/openstudio-diagnostic \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DOPENSTUDIO_ENABLE_CALLBACK_DIAGNOSTICS=ON -DOPENSTUDIO_APP_VERSION=0.1.09 \
  -DOPENSTUDIO_REQUIRE_ARA=OFF -DOPENSTUDIO_ENABLE_EXTERNAL_PYTHON_AI_FALLBACK=OFF
cmake --build build/openstudio-diagnostic --target OpenStudio -j 18
python3 tools/host/c6_native.py artifacts/mac/t066/c6/timing02 42 --diagnostic-host --diagnose
python3 tools/host/save_probe.py
python3 tools/host/c6_native.py artifacts/mac/t066/c6/state02 42 --diagnostic-host --diagnose
cmake --build build/openstudio-diagnostic --target OpenStudio -j 8
```

Skip the clone and frontend copy if already prepared. The save probe
checks the patched JUCE input hash and restores the header after compiling.
The last build restores the ordinary diagnostics binary. Inspect each
run's `identity.json`, `native.json`, `c6.json` and `c6.log`. Require
`telemetry.state_timing` for the save breakdown. A short diagnostic can
exit successfully with `qualified: false`.

### T066 local OpenStudio save fix

The [host patch](openstudio-save.patch) applies to OpenStudio v0.1.09
(`ecb2a1f70fb084f43ecb71ff70054ba2e5e0f8a2`). It changes the local host
and its CMake patch for the pinned JUCE source. The installed app and
Cumulus bundle stay unchanged. The separate diagnostic build cannot
replace the designated Release for qualification.

1. For the native VST3 wrapper, move ownership of the processor lock from
   the generic serializer into snapshot capture. Keep the message thread
   requirement, parameter flush including any zero-frame processing,
   component and controller calls, host value preservation and live
   restoration together. Serialize the two private streams and saved
   parameter values after releasing the lock. Keep the original XML
   element order, successful empty streams and omitted failed streams.
   Other processor formats retain their existing paths.
2. The split alone left some collisions during the remaining locked work.
   For live track VST3 reads and restores the control thread now yields
   until the transport cursor advances after processing. It holds neither
   graph nor processor lock during this wait. The wait budget is two block
   periods capped at 2 ms per request. Stopped playback, offline rendering,
   stale device clocks and blocks with more than 1 ms remaining bypass it.
   No wait or additional operation was placed on the audio thread.
   This is a scheduling hint. A seek, preemption or unusually slow plug-in
   still permits collisions. The lock protects the snapshot in all cases.

#### Repeat on a clean checkout

Use the build steps in the preceding section, applying the patch after
cloning and before CMake configuration. Skip the old `save_probe.py`
instrumentation, which is pinned to the original JUCE implementation.
The current local checkout already contains this patch.

```sh
git -C .cache/OpenStudio-0.1.09 apply --check "$PWD/tools/host/openstudio-save.patch"
git -C .cache/OpenStudio-0.1.09 apply "$PWD/tools/host/openstudio-save.patch"
cmake --build build/openstudio-diagnostic --target OpenStudio -j 16
d=artifacts/mac/t066/c6
python3 tools/host/c6_native.py "$d/repeat-copy" 32 --diagnostic-host --copy-control
python3 tools/host/c6_native.py "$d/repeat-save" 42 --diagnostic-host --diagnose
python3 tools/host/c6_native.py "$d/repeat-30" 1800 --diagnostic-host --diagnose
python3 tools/host/check_save_run.py "$d/repeat-30"
```

Use fresh paths. The 1800-second driver exits nonzero for a diagnostic
host even if no skips occur. Inspect `native.json` for all blockers and
run the separate save regression check. It checks both captured states,
the 13 host parameter IDs and normalized values, skip totals, tagged
continuity and fault counters. It does not approve a host or a release.

#### Short comparisons

All three 42-second runs used the same candidate, monitor and diagnostic
configuration. Each exercised nine paired saves at 96 kHz/64. The
32-second copy control included 40 reads each of 97, 130982 and 261766
bytes. Its original baseline used the installed app. The split and
aligned runs used local host builds. See each run's `identity.json`,
`native.json`, `c6.json`, `states/` and `samples/` under
`artifacts/mac/t066/c6/`.

| Run | Host change | Effect skips during saves | Effect skips during restores | Monitor skips | Continuous monitor |
|---|---|---:|---:|---:|---|
| timing01 | Diagnostic baseline | 18 | 0 | 0 | Yes |
| split-save | Snapshot only | 3 | 0 | 0 | Yes |
| aligned-save | Snapshot and scheduling | 0 | 0 | 0 | Yes |
| copy01 | Installed baseline | 17 | 0 | 157 | No |
| split-copy | Snapshot only | 1 | 1 | 2 | No |
| aligned-copy | Snapshot and scheduling | 0 | 0 | 0 | Yes |

The final short save run observed 63,049 callbacks, zero new deadline
misses and zero new arrival gaps. The 80 µs p99 belongs to the ending
rolling window of 14,853 callbacks. The session maximum was 107.625 µs.
A clean patch replay produced identical OpenStudio sources and the
same JUCE wrapper hash after two CMake patch passes. See
`clean-check/verified.txt`. The build retained the existing JUCE virtual
destructor warnings.

#### 30-minute native stress result

`aligned-30` used the same local host, monitor and candidate hashes as
`aligned-save`. See the run's `identity.json`, `native.json`, `check.log`,
`c6.json`, `c6-host.log`, `samples/` and `states/`. At 96 kHz/64,
2,700,192 callbacks advanced over 1,800.119 seconds. The tagged monitor
was continuous throughout the measured interval. The app restored the
44.1 kHz/16 device settings. Device and host xrun counters did not
increase. The separate driver counter was unsupported.

| Observation | Result |
|---|---:|
| Paired save windows | 360 |
| Busy skips inside saves | 0 |
| Busy skips during editor opens, closes or quality restores | 0 |
| Busy skips outside all measured operations | 1 on the first effect |
| New device callback processing deadline misses | 0 |
| New late callback arrivals | 3 |
| Device-session maximum processing time | 123.417 µs |
| Ending rolling p99 upper bin edge (13,852 callbacks) | 85 µs |

All 720 component CRCs were valid. Each XML snapshot had all 13
normalized parameter values, with Freeze matching the component. The
two tracks contained independent holds in 359 pairs. Both 97-byte
components in `states/224.json` were live with Freeze off at 1121.025 s.
This was a valid live save. It did not exercise held-state recall.

The arrival counter advanced from 113 to 116 between compact polls
5319 and 5320 (callbacks 1,674,431–1,674,896). The last gap was
2.657 ms at callback 1,674,714. The entire interval lies after the
preceding save ended at 1,671,382 and before the next editor open at
1,677,765. No skip was observed there. The only skip occurred much
later, between the end of save 358 at callback 2,698,845 and the
snapshot before closing the editors at 2,705,022 (1790.908–1795.026 s
by callback count). It was already recorded before the close request.
The snapshots cannot determine its exact block, lock owner or audible
effect. A future diagnostic should capture the failed try-lock callback
index and competing control operation in bounded storage.

The full driver returned nonzero as required. The separate save check
also returned nonzero for the unmatched held pair and outside skip.
Keep T066 open for the remaining native faults, absent track batch
evidence and designated-host requirements. Zero skips inside the measured
save operations is specific to this modified host and run.

#### Project regression checks

The same local host and plug-in hashes passed 34 scan checks and 14
external-effect checks (`aligned-compat/observations.json`). The first
project replay analysis expected an unsampled Position knot at frame
28839. Its adjacent edits fell at frames 28838.892775 and 28839.124300.
OpenStudio's `AutomationList::deliverSampleAccuratePoints` evaluates the
line between them. Both playback and export delivered 0.42212564 there.
The verifier now evaluates continuous lanes at the playable sample and
still requires the matching value within the original tolerance. The
regression test rejects either raw endpoint and an incorrect intermediate
value. It leaves recorded lane data and discrete controls unchanged.

Rechecking the retained session passed both held and marked sound
fingerprints, reopen, bypass and delivery. Live and offline playback
matched across 308,700 frames and the Release WAV matched the diagnostic
render. See `aligned-compat/history-r0as7j9m/project-summary.json`.
The Mac fast and installed-host regression profiles passed separately in
`artifacts/20261217-194448-fe79e9a5/` and `artifacts/20261217-194539-aca5a7a7/`.

### T066 callback arrivals and infinite tails

All paths below refer to `artifacts/mac/t066/c6/`. The archived
`aligned-30` run used Cumulus `cf6be14b…` and diagnostic OpenStudio
`13bb8298…`. Its arrival threshold at 96 kHz/64 was 1.417 ms, the
larger of two periods and one period plus 0.75 ms.

#### Core Audio overloads

The creation times of `aligned-30/samples/5319.json` and `5320.json`
bracket all three late arrivals at 19:27:54.876–19:27:55.262 EST on
December 17. In that interval the unified log records three HAL overloads
with safety violations on the built-in output and three skipped cycles
in the OpenStudio process. See `hal-overloads.log` and
`aligned-30/display-window.log`. The HAL client durations were about
34, 39 and 38 µs. The first and third reports show scheduler latency of
1.274 and 1.999 ms against a 0.667 ms period. The middle report is
truncated. The last scheduler delay plus one period agrees within 9 µs
with the last 2.657 ms callback interval. Both the app's xrun counters
and the separate tagged playback track missed these physical I/O events.

The kernel started powering up an external display at 19:27:54.641.
OpenStudio received the display reconfiguration notification at
19:27:55.061, just after the overloads. This is a plausible trigger.
The trace establishes late HAL scheduling but cannot attribute the delay
to a particular kernel operation. Use a process-scoped display and idle
sleep assertion for the rerun. It expires when the command exits. No
system power preferences, buffer size limits or timing thresholds change.

#### Tail resets

The first failed track's source in `aligned-30/0.wav` goes silent from
1791.25003125 to 1792 s. The second track remains active. Converting
the two bracketing callback counters to transport time using the start
snapshot gives 1791.913333–1796.031333 s. The 650 ms quiet detector
can fire at about 1791.9 s, subject to the processed signal also being
quiet. A control timer checks every 250 ms. It takes the processor lock
to reset an expired tail. The audio thread falls back to dry audio on
a failed try-lock.

JUCE returns positive infinity for the VST3 infinite tail. The track
sum discarded every non-finite term, leaving Cumulus a zero minimum
drain time. The host could therefore deactivate and reactivate a frozen
effect during a quiet passage. In the 120 s unmodified-tail control
`fault-before`, the new event log recorded five such resets. The first
effect reset at 63.955333 and 111.942 s. The latter is the same P/H/T,
mode and quality phase as 1791.942 s (1680 s later). The second effect
reset at 7.967333, 55.928667 and 103.915333 s. No try-lock failed in
this control. The new playback regression rejected these resets even
though all 24 pairs of saved states passed.

In `fault-injection` a control-only build held that same reset lock an
extra millisecond on the timer thread. Four resets produced six failed
try-locks, all with the same processor marked as resetting, all outside
the scripted operations. Callback 178919 on the first effect occurred at
111.966667 s, equivalent to 1791.966667 s in the original workload.
This reproduces the mechanism and track at the relevant phase. The
original run did not log the lock owner, so that attribution remains
probable. The injected run is unsuitable for performance claims.

The updated `tools/host/openstudio-save.patch` includes the earlier
save changes. It preserves positive infinity in the real-time track
sum, reserves a sentinel above the largest finite budget, skips quiet
expiration while infinite, and re-arms the finite countdown if the
tail changes. The offline estimator is unchanged. Callback diagnostics
publish up to 512 events of each type in preallocated storage. Only the
control thread constructs JSON. The analyzer checks the immutable prefix,
counter totals, event ordering and callback range. A truncated log fails
analysis. The reset flag identifies an active reset for that processor.
A false flag does not identify any other owner. `fault-control.patch`
and `fault-injection.patch` preserve both controls. The final patch
contains no injected wait. Replaying it on clean files from OpenStudio
`ecb2a1f70fb084f43ecb71ff70054ba2e5e0f8a2` reproduced the five edited
files byte for byte.

#### Save phase and device selection

In `aligned-30`, save 224 started about 2.069 s into its five-second
transport cycle. Freeze had ended at 2 s. The 200 ms poll plus bridge
delay could push a 0.75 s wall-clock trigger past that edge. The driver
now requests each save from 1.60 s in the transport cycle, inside the
1.50–2.00 s held interval. It records the triggering transport position
and still verifies the actual saved states. No failed pair is discarded.

The first attempt with the updated host, `infinite-30`, stopped before
playback when the current default output accepted only 48 kHz. The
original device setup was restored. The optional `--studio-speakers`
flag reads the built-in speakers' current settings through Core Audio,
seeds only the private profile and compares the hardware settings again
after exit. No default device selection is changed. Rebuild the helper
and use a fresh directory for the 30-minute diagnostic.

```sh
swiftc -module-cache-path .cache/swift-module-cache tools/host/c6_output.swift -o build/c6_output
cmake --build build/openstudio-diagnostic --target OpenStudio -j 16
d=artifacts/mac/t066/c6/infinite-speakers-30
/usr/bin/caffeinate -di python3 tools/host/c6_native.py "$d" 1800 --diagnostic-host --diagnose --studio-speakers
python3 tools/host/check_save_run.py "$d"
```

The driver returns nonzero for a separate diagnostic host. The independent
regression checks saves, skips, resets, continuity and available fault
counters. It cannot qualify the installed application.

#### 30-minute result

`infinite-speakers-30` ran the patched private host `07f90ac1…` with the
same Cumulus and C6Tag hashes as `aligned-30`. The warm-up counters
are excluded from the deltas. The device stayed at 96 kHz/64 throughout
the measured interval. The Core Audio probe verified the speakers
returned to 44.1 kHz/512. The original run used 44.1 kHz/16 before and
after playback. See `speaker-before.json`, `speaker-after.json`,
`identity.json`, `driver.sha256`, `native.json`, `c6.json`, `phase.log`
and `check.log`.

| Observation | Result |
|---|---:|
| Wall time and callbacks | 1800.144 s and 2,700,237 |
| Busy skips across all three tracks | 0 |
| Control-thread tail resets | 0 |
| New arrival gaps and processing misses | 0 |
| Reported device and host xrun deltas | 0 |
| Device-session maximum processing time | 139.417 µs |
| Ending 10 s rolling p99 upper bin edge (13,572 calls) | 85 µs |
| Compact polls and longest interval | 8,648 and 509 ms |
| Independent held pairs | 360/360 |
| Validated CRCs and parameter snapshots | 720/720 |

All paired save windows fell between 1.601 and 1.834 s in their
respective five-second cycles. Tagged monitor continuity covered the
entire measurement. No independent driver xrun count was available.
The save regression passed. Native qualification returned nonzero as
expected for a separate diagnostic host, enabled snapshots and zero
measured track batches. The patched host is local. The installed
application and Cumulus binary remain unchanged.

#### Separate regression profiles

The fast profile passed in `artifacts/20261217-222037-dfa45ea1`. The
installed-host profile passed all seven cases in
`artifacts/20261217-223133-a905e5e3`. Preserve the preceding failures.

- `20261217-222127-2f2206d1` and `20261217-222332-85a09d2a` reached
  OpenStudio's boot timeout fallback with no effect loaded. A diagnostic
  File > Open experiment in `20261217-222533-0ffed2cd` timed out in a
  hidden web view. The project loader waits for an animation frame.
  macOS recorded the display turning off during that experiment. This
  explains a way startup can stall. The first two attempts did not
  record web view visibility. The experiment was removed.
- With the display awake, `20261217-222924-911746b6` reopened the project
  but rejected the first track's active 220 Hz tag before comparing
  recall. The component matched byte for byte on all three reloads.
  The phase shift inside the capture reduced the coherent estimate to
  32.736 against 50 required, despite values of 187.594–199.817 in the
  first twenty 50 ms windows. See
  `integration/history-427go5fc/source-check.json`. The phase shift's
  origin remains unresolved. The verifier and thresholds are unchanged.

### T066 serial track timing

OpenStudio 0.1.09 reads `trackExecution.batches` and `deadlineMisses`
from its parallel executor in `AudioEngine::getRealtimeTrackExecutionDiagnostics`.
`TrackProcessor` publishes a nonzero parallel graph generation only for
native NAM processing chains. The engine requires at least two eligible
isolated tracks. Both Cumulus inserts and C6Tag are hosted VST3s. They
run serially on the device thread even with 35 workers available. The
zero parallel batch count was accurate. Those counters could never
establish timing coverage for this project.

The [private host patch](openstudio-save.patch) now times each serial
`tryProcessBlock` with the same clock as callback entry. The C6 driver
enables `OPENSTUDIO_SERIAL_TRACK_TRACE` only for diagnostic playback.
Before registering the device callback the engine allocates and touches
8,200,000 fixed 32-byte records. The callback writes to this bounded
array and updates live counters. It keeps the existing routing and
thread assignments. After removing the callback the host writes
`serial-tracks.bin`. No file access or allocation occurs in the timing
probe on the audio thread.

The little-endian header (`<8sQQQ`) contains `OSTRK001`, ticks per
second, row count and overflow count. Each row (`<QqIIII`) stores the
callback number, signed playback key, entry and exit offsets in ticks,
frames and sample rate. Full snapshots supply the key-to-track map.
The decoder requires exactly one valid call per track per callback
after the start counter through the end counter inclusive. Dropped,
overlapping, rejected, misidentified or missing rows invalidate the
observation. Missing serial timing remains unknown even when the
parallel counters show zero faults.

Track times include the host processor wrapper. The pair spans the
earliest Cumulus entry through the latest Cumulus exit including
intervening work. C6Tag must run outside this span. Each finish is
checked against the callback's 64/96000 s deadline. The decoder also
compares nearest-rank p99 and worst durations against the single and
pair limits using integer ticks. `check_save_run.py` verifies the trace
hash, recomputes the report and checks all captured playback calls,
including startup and stop. These observations supplement the module
harness. They do not isolate DSP time or prove hardware continuity.

All evidence paths below are relative to `artifacts/mac/t066/c6/`.
The 42-second pilot `serial-42` recorded 189,111 calls over 63,037
callbacks with zero late finishes and nine independent held pairs.
The patch replayed byte for byte against all five files at the pinned
OpenStudio revision in `serial-replay`.

#### First full trace and two additional failures

`serial-30` used private host `bf7d73c2…`. Over 1800.317 s the trace
covered 8,101,503 calls across 2,700,501 callbacks. The Cumulus pair
took 72.292 µs at p99 and 127.583 µs at maximum. No track finished
late. Skips, tail resets, new arrival gaps and callback misses were
zero. The independent check failed on two other observations.

* In samples 2403 and 2404 the transport advanced from 641.595333 s
  to 641.993333 s around the 641.6 s save trigger. Both components
  in `states/128.json` contained 97 bytes with Freeze off, consistent
  with reaching the release at 642 s. There were 359 independent
  held pairs. The driver now reduces its 200 ms wait near the
  trigger and rechecks transport before saving. It keeps the same
  automation, trigger, number of requests and validation of the
  returned states. Native workload checks now require every pair.
* The streaming window fell back twice. Both exact reads also missed,
  concealing two 64-frame stereo blocks (256 channel samples). Samples
  1561–1562 bracket the first at 389.615–389.915 s and 3738–3739 the
  second at 1030.823–1031.115 s. The monitor's longest consecutive
  sequence began at frame 98,964,735 (1030.883 s). The counters do
  not distinguish a busy buffered-reader lock from unavailable data.
  No device or host xrun was reported. Keep the failed continuity
  result even though all track deadlines passed.

The private `RealtimeSourceReadWindow` used to request a new 512-frame
window when the next block no longer fit. An immediate exact fallback
can encounter the same unavailable reader. A fixture withholding the
reader for one 64-frame block at position 512 reproduced the failure.
The host now attempts a refill on the last small cached block before
exhaustion using a second preallocated buffer. A failed refresh keeps
the current samples intact. A real miss still takes the original
zero-timeout path and counts any concealment. There is no retry loop.
All seven reader checks passed, including failure at the earlier refill,
bit-exact seeks, EOF and genuine read failure. See `window-red.log`,
`window-green.log` and `window-replay` for the seven-file patch replay.

Run the following after applying the patch to a clean checkout as
described above. Use a new output directory for each trial.

```sh
python3 -m unittest tests.integration.test_c6
node --test tests/integration/c6_poll.test.cjs
cmake --build build/openstudio-diagnostic --target OpenStudio -j 16
d=artifacts/mac/t066/c6/serial-window-30
/usr/bin/caffeinate -di python3 tools/host/c6_native.py "$d" 1800 --diagnostic-host --diagnose --studio-speakers
python3 tools/host/check_save_run.py "$d"
```

#### Full rerun with early refill

`serial-window-30` used private OpenStudio `19cda75b…`, unchanged
Cumulus `cf6be14b…` and C6Tag `8278efae…` at 96 kHz/64. The measured
1800.067 s included callbacks 2,276–2,702,397. The trace and live
counter agreed on 8,100,366 serial calls for 2,700,122 callbacks.
Parallel batches remained at zero. All 8,104,893 playback calls
including startup and stop passed the independent replay.

| Scope | p99 µs | p99 % of period | Max µs | Max % of period | Peak callback |
|---|---:|---:|---:|---:|---:|
| First Cumulus | 48.000 | 7.20 | 84.375 | 12.66 | 566,043 |
| Second Cumulus | 28.583 | 4.29 | 59.833 | 8.98 | 488,269 |
| Serial pair | 70.417 | 10.56 | 149.250 | 22.39 | 998,145 |
| C6Tag | 2.083 | 0.31 | 24.167 | 3.63 | 1,334,612 |

No late track finishes, callback misses, new arrival gaps, busy skips,
tail resets, streaming fallbacks, concealed samples or reported host
or device xruns occurred. The session maximum callback took 154.542 µs.
The tagged sequence covered the entire measured interval. Driver-only
xrun telemetry remained unavailable. All 360 pairs held independent
audio, all 720 component CRCs and parameter snapshots passed, and save
requests landed 1.600–1.649 s into their cycles. The speakers returned
to 44.1 kHz/512. See `native.json`, `serial-tracks.bin`, `check.log`,
`driver.sha256`, `identity.json` and `speaker-{before,after}.json`.

The independent check exited zero. Native qualification exited nonzero
with two remaining blockers, the separate diagnostic host and enabled
snapshots. The installed Release is unchanged. The successful rerun
does not resolve the earlier failures or qualify that application.

#### Regression profiles and output selection

The fast profile passed in `artifacts/20261217-234327-fe9f77b0`. The
installed-host run in `artifacts/20261217-234721-ab9b2a4f` stopped
during insertion because the Bluetooth output opened at 48 kHz when
the test requested 44.1 kHz. Preserve that failure. With the optional
speaker selection, all seven cases passed in
`artifacts/20261217-234842-ce673204`. Each private profile restored
44.1 kHz/512. The helper reads Core Audio and seeds OpenStudio's private
device settings without changing the default output. Build `c6_output`
as above before using this option.

```sh
CUMULUS_STUDIO_SPEAKERS=1 /usr/bin/caffeinate -di python3 tools/validate.py --profile host
```

The two full C6 runs retain their exact scripts under `driver/`.
The speaker setup moved to `openstudio.py` after the full rerun so
the installed-host profile can reuse it. C6 still requires the
explicit `--studio-speakers` option to select that output.
After the move, `shared-speakers-42` passed the save and timing replay
for 63,107 callbacks and nine independent held pairs. All 13 Python
C6 tests and both polling tests passed.

### T066 OpenStudio Release without diagnostic snapshots

The installed 0.1.09 executable still matches the research pin
`a80e5d31…`. In `artifacts/mac/t066/c6/release-installed-42` it processed
63,106 measured callbacks with continuous monitor audio. With callback
diagnostics compiled out, compact telemetry reported
`not_collected_in_this_build` and returned no per-track counters. The
parallel executor was idle. More polling cannot recover these observations.
An empty skip map and null deadline count block qualification.

The [local patch](openstudio-save.patch) adds cumulative playback health
to the Release host while keeping callback diagnostics, ARA diagnostics
and hang monitoring off. The existing save, infinite-tail and read-ahead
fixes remain applied. No Cumulus code changed. Release measures elapsed
time on the device thread and retains only counts and maxima. It does
add clock reads and atomic operations to that host. There is no per-call
trace, histogram, stage sampling or callback file I/O. A fresh process
plays once. Compact telemetry supplies both boundaries, every poll and
one post-stop report. No full debug endpoint is called. Only the explicit
diagnostic mode takes debug snapshots around operations.

The checker requires the complete contiguous span of playing callbacks
to enclose the timed interval. It checks each of the three track identities,
one insert each, matching call counts, no duplicates, no rejected calls,
constant frames and rate, no busy skips, zero processing misses and no
arrival gap above the existing threshold. It also checks monitor continuity,
device and host counters, saves, editor churn and watchdog coverage.
The host measures from the first serial track entry to the final exit,
including C6Tag. That span bounds the Cumulus pair from above. The
number exceeding the p99 limit must be at most floor(N/100) for each
track and for this span. This verifies the nearest-rank limit without
claiming an exact p99. A complete on-time callback bounds all its track
finishes. Raw per-call distributions remain separate diagnostic evidence.

#### Reproduction

Use the pinned source, prepared frontend and dependencies described above.
Apply the current patch once. This workspace reused the populated source
directories from the diagnostic build with CMake's disconnected FetchContent
mode. Use a separate build directory and the existing Core Audio helper.
Pin the executable hash before launching the test. A rebuilt executable
may have a different hash and needs its own identity review.

```sh
cmake -S .cache/OpenStudio-0.1.09 -B build/openstudio-release \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DOPENSTUDIO_ENABLE_CALLBACK_DIAGNOSTICS=OFF -DOPENSTUDIO_APP_VERSION=0.1.09 \
  -DOPENSTUDIO_REQUIRE_ARA=OFF -DOPENSTUDIO_ENABLE_EXTERNAL_PYTHON_AI_FALLBACK=OFF
cmake --build build/openstudio-release --target OpenStudio -j 16
shasum -a 256 build/openstudio-release/OpenStudio_artefacts/Release/OpenStudio.app/Contents/MacOS/OpenStudio
d=artifacts/mac/t066/c6/release-candidate-30
/usr/bin/caffeinate -di python3 tools/host/c6_native.py "$d" 1800 --studio-speakers \
  --release-sha256 7ca41ac48052f714eeaa4c2462b36d90ee7f191dec026c8dc5f1143e71957d1d
python3 tools/host/check_save_run.py "$d"
```

At the time of this trial, without `--release-sha256` the default
target was the installed executable. The candidate
option rejects diagnostic snapshots, copy controls and changing binaries.
The command retains a nonzero qualification exit for an alternate host.
Review `candidate_stress_passed` independently of `qualified`. To qualify
the system installation, that build would need equivalent telemetry
and fixes. The project subsequently designated the local Release below.

#### Release candidate results

The 42-second pilot `release-candidate-42` passed the playback and save
checks. The full `artifacts/mac/t066/c6/release-candidate-30` run used
Cumulus `cf6be14b…` and C6Tag `8278efae…`. At 96 kHz/64 the device
period was 666.667 µs. No snapshot windows or serial trace were present.

| Observation | Result |
|---|---:|
| Measured wall time and callbacks | 1800.062 s and 2,700,170 |
| Complete playback span, including startup and stop | 775–2,702,456 |
| Calls per track over complete playback | 2,701,682 |
| Maximum callback | 134.958 µs |
| Maximum serial span including monitor | 131.708 µs |
| Maximum Cumulus A and B | 87.375 and 71.125 µs |
| Maximum C6Tag | 15.625 µs |
| Single and serial p99 threshold exceedances | 0 |
| Late arrivals, processing misses, invalid calls and busy skips | 0 |
| Host and device xruns and concealed samples | 0 |
| Compact polls and longest gap | 10,271 and 509 ms |
| Independent held pairs and validated states | 360/360 and 720/720 |

Monitor continuity covered the interval. Independent driver-only xrun
telemetry was unavailable. The speakers returned to 44.1 kHz/512.
The independent checker passed. The sole native qualification blocker
was the local host hash. See `identity.json`, `driver.sha256`, `c6.json`,
`native.json`, `check.log`, and the archived driver. The patch replay in
`release-work/replay` matched the seven source files byte for byte.

All 14 Python C6 tests and three JavaScript polling tests passed. The
fast profile passed in `artifacts/20261218-034253-dea9ea2c`. All seven
installed-host regression cases passed in
`artifacts/20261218-083833-37d3d7ce` using private speaker selection.
These separate cases do not establish C6 timing on the installed host.

### T066 designated OpenStudio Release

The project now uses the [pinned Mac host](../../specs/001-clouds-vst/research.md#designated-mac-host)
for FR-015 and native C6. The executable and 68 frontend assets matched
the build identity. The patch digest matched the earlier candidate run.
The runner checks the executable and all 211 bundle files before use.
It also checks each new disposable copy before adding the driver.
Neither a missing cache nor a changed bundle falls back to the system
installation. The separate candidate and diagnostic modes remain
ineligible for qualification. See the [Mac commands](../../specs/001-clouds-vst/quickstart.md).

All seven host cases passed in `artifacts/20261218-093101-86838d60`.
The fresh default run in `artifacts/mac/t066/c6/designated-30` used
the same host, source bundle and Cumulus executable. It returned zero
with `qualified: true` and an empty blocker list. The candidate-only
flag is false because no candidate override was used. No diagnostic
snapshots, trace or copy controls were enabled.

| Observation at 96 kHz/64 | Result |
|---|---:|
| Measured duration and callbacks | 1800.098 s and 2,700,168 |
| Calls per track including startup and stop | 2,701,677 |
| Maximum callback | 121.417 µs |
| Maximum serial span including C6Tag | 118.375 µs |
| Maximum Cumulus A and B | 89.375 and 72.958 µs |
| p99 threshold exceedances, deadline misses and late arrivals | 0 |
| Skips, concealments and reported device or host xruns | 0 |
| Independent held pairs and verified states | 360/360 and 720/720 |

Tagged continuity covered the interval. The independent check passed.
Driver-only xrun telemetry was unavailable. The device returned to
44.1 kHz/512. Preserve `identity.json`, `native.json`, `c6.json`,
`check.log`, `driver.sha256` and the earlier failed trials. This pass
applies to the designated Mac native C6 run only.

## T066 Mac module matrix, December 18

The designated OpenStudio run above and the current module share
SHA-256 `cf6be14bec27b743ac62cd68b447e7d0e6ddd5a084b3c0f910ba29751e2996f0`.
The older fragment and C6 harness captures used `520fbbd2…`. Both were
repeated. Paths below are relative to `artifacts/mac/t066/`.

### Workload and reruns

Use an uninstrumented Mac Release build with the generated P/H/T fixtures.
The default is one cell at a time. Each real-time cell uses a fresh host
process and a dedicated paced loop. An optional worker count permits
independent concurrent processes on a development machine. A two-instance
cell always processes both instances serially in one loop. Short splits
and offline batches cap concurrency at four. The groups run separately.
Keep trials in new directories. To run and verify from the project root:

```sh
cmake --build build --target benchmark_host Cumulus --parallel 8
d=artifacts/mac/t066/matrix-new
/usr/bin/caffeinate -i python3 tools/host/performance.py "$d"
python3 tools/host/performance.py "$d" --audit
/usr/bin/caffeinate -i python3 tools/host/performance.py "$d-retry" --retry "$d"
python3 tools/host/performance.py "$d-retry" --audit
```

Use `--kind real-time` or `--kind offline` and `--group nominal` or
`--group splits` for diagnosis. Only the full selection covers all
2,004 cells. A retry or filtered run does not replace a full sweep.
The audit reads raw ticks, checks the pacing schedule, recomputes
statistics, checks the saved records and writes `measurements.csv`.
A recorded failure still produces a nonzero audit status. An inconsistent
trace raises an error. See `manifest.json` for identities and selection,
`summary.json` for failures and comparisons, and per-cell `result.json`,
`capture.json`, `ticks.bin` and `host.log` for evidence.

Each nominal cell fixes rate, block size, channel material, instance count,
mode, quality and processing mode. The zero block field in split names
denotes a 64-frame period divided at the final numeric field. Split
calls use Spectral quality 0 with staggered Position and Freeze events.
The host reads the fixture channels at the device rate by nearest
preceding source frame, with the second instance offset eight seconds.
It checks a dry impulse in both channels, raises the blend after 50 ms
and repeats a 26-second timeline including two seconds without new
excitation. The nominal cases also automate continuous parameters each
block, pulse Trigger and alternate Freeze. Real-time observations span
at least 10 s warm-up and 60 s measured, rounding each up to whole
periods. Cold and warm-up samples count against absolute peak limits.

Each binary row contains five little-endian 64-bit ticks for entry,
midpoint, exit, due time and host completion. A single instance repeats
the midpoint as exit. Both sides of a split share due and completion
ticks. Timings charge an extra tick and round nanoseconds up. Only
the paced period includes preparation, output checks and hashing.
Offline throughput is the sum of bounded process times divided by the
rendered duration. Matched live and offline output fingerprints cover
the first 26 seconds, both channels and every instance. This checks
consistency across process modes. Musical reference comparison, listener
approval, reviewed baselines and the separate memory gates remain distinct.

### Initial measurements

The 30-minute current harness run `c6/current-harness-30` passed 2,700,000
periods. Serial pair p99 was 117.584 µs and maximum was 251.875 µs.
There were 3,600 saves, 180 opens, 180 closes and 90 UI stalls. Closed
process footprint decreased by 1,671,096 bytes. This is a process-level
measurement. The designated native C6 evidence remains applicable.

An initial 1,024-frame pilot exposed an SDK host buffer reuse error.
The default Rig owned 128-frame buffers. A size-only prepare could
retain those buffers. The host now unprepares them before sizing the
cell. All four 44.1 kHz quality probes then measured 176 samples.
The full sweep confirmed exact 176, 192 and 384 sample adapter delays.

`matrix-mac-01` ran with up to 12 nominal processes and four split
or offline processes, recording 46,907,910 real-time processor calls.
The 1,002 live/offline comparisons matched. No offline speed regression
decision is possible without an approved baseline.

| Workload | Passed / run | Largest individual p99 / period | Largest pair p99 / period |
|---|---:|---:|---:|
| Real-time nominal | 945 / 960 | 8.41% | 15.50% |
| Real-time splits | 38 / 42 | 11.23% | 20.60% |
| Offline nominal | 960 / 960 | — | — |
| Offline splits | 42 / 42 | — | — |

The slowest offline pair averaged 0.02133 process seconds per audio
second. All nominal processor durations passed. Fifteen nominal cells
recorded 38 late periods. The 48 kHz 4+60 single split recorded five.
All 43 deadlines elapsed before the first public call began. Processor
time cannot explain those individual late starts. Three 96 kHz splits
exceeded peak headroom, one single 8+56 and both paired 1+63 and 63+1.
The separate `matrix-pilot` single 1+63 also exceeded its cold peak
limit and saw ten late periods.

### Isolated retries and remaining failures

The first isolated retry `matrix-mac-02` failed 15 of the original
19 cases. All 15 had late periods. The original single 1+63 pilot passed
in `matrix-pilot-02`. Repeated short clock-only and module-loaded
startup controls in `matrix-work/` could not reproduce the delays.
Concurrency alone does not explain the failures. The full runs recorded
delay before entry even in isolated processes.

The original host (`dbcd179b…`) ran matrix processing on the loading
thread. The revised host (`4a4f5d1e…`) uses a dedicated audio thread
like C6 and schedules the first wake 50 ms further ahead. There are no
process calls in the lead interval. The cold callback and every subsequent
deadline remain scored. No DSP, binary, clock, workload or limit changed
on the plug-in side. The two host changes were tested together, so their
individual effects remain unknown.

`matrix-mac-03` repeated all 19 initial failures one at a time. No
period was late. All 15 nominal retries and the 4+60 and 8+56 splits
passed. Both paired 96 kHz one-frame splits still exceeded processor
headroom. The 1+63 pair also missed its one-frame processing deadline
at step 184068. The separately retried `matrix-pilot-03` single 1+63
had a bounded peak of 10.417 µs, just over the exact 10.416667 µs
deadline after the extra clock tick and upward rounding.

The final isolated repeats `matrix-mac-04` and `matrix-pilot-04` had
zero late periods and zero processing deadline misses. Times below are
µs for the one-frame side. All p99 limits passed. The peak limits are
3.646 µs per processor and 7.292 µs for the pair.

| 96 kHz split | First max | Second max | Pair max | Result |
|---|---:|---:|---:|---|
| Single 1+63 | 7.709 | — | — | Failed first peak and cold call (5.250) |
| Pair 1+63 | 7.750 | 3.500 | 7.834 | Failed first and pair peaks |
| Pair 63+1 | 2.209 | 1.209 | 3.292 | Passed repeat |

The worst unedited first call in the 1+63 pair, step 184068, took
0.084, 0.042, 23.000 and 0.084 µs across the four matrix trials. The
last two failures peaked at steps 59440 and 165758 without Position
or Freeze events. Same-step behavior does not demonstrate a repeatable
DSP spike. These wall-clock observations cannot distinguish interruption
from execution stalls. Retain the failures. Do not subtract the outliers
or accept the matrix on the basis of selected repeats.

Replaying all eight trials reproduced their timing summaries and
generated per-scope, per-side `measurements.csv` files. The 47 additional
live results matched their corresponding original offline fingerprints.
See `matrix-work/retries.json` and regenerate it from the root with
`PYTHONPATH=. python3 artifacts/mac/t066/matrix-work/compare_retries.py`.
The fast profile passed in `artifacts/20261218-134018-c5917102`.
A complete passing sweep on one host revision remains outstanding.
