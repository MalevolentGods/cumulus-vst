---
description: "Dependency-ordered implementation and qualification of Cumulus"
---

# Tasks for Cumulus — a Clouds-inspired VST effect

**Inputs** — [Plan](plan.md), [specification](spec.md), [research](research.md), [instance model](data-model.md), [quickstart](quickstart.md), [constitution](../../.specify/memory/constitution.md) and the [host](contracts/host-editor.md), [state](contracts/state.md) and [validation](contracts/validation.md) contracts.

## Format and execution rules

Paths in tasks start at the repository root. Design links are relative to this file. Each model link gives the exact field label from the indicated table row or capture section, with Quality identifying the dimensions table and optionality left in the model. Case IDs include every stimulus and pass condition in the validation contract. Apply M and X to every audible case.

Work in order except for the independent [P] batches listed below. [USn] identifies the corresponding story. For each behavior including tooling, run the smallest new test first and retain the intended failure, implement minimally, then refactor green. Register cases with CTest or the runner as added. Exercise DSP headlessly and host behavior through the staged module. Run fast on every change once bootstrapped and host after integration changes. Attach evidence to review and block merges on failures. Keep missing checks visible even during bring-up.

## Phase 1 — Setup

- [X] T001 [P] Write missing, modified and wrong-revision dependency rejection tests in `tests/integration/test_inputs.py` against research §1 and §4.
- [X] T002 [P] Define profile case sets and failure exercises for missing fixtures, partial results, stale hashes, timeouts, validator omissions and filtered runs in `tests/cases.json` and `tests/integration/test_runner.py`.
- [X] T003 Lock recursive SDK and VSTGUI revisions, Clouds file hashes and stmlib gitlink in `cmake/inputs.json` and implement isolated verified cache preparation in `tools/inputs.py` without touching the original checkout.
- [X] T004 Configure C++20, SDK hosting, validator, VSTGUI, CTest, independent reference and portable core targets in `CMakeLists.txt` and isolated bundle staging without auto-install in `cmake/Stage.cmake`. Exclude caches and generated artifacts in `.gitignore`.
- [X] T005 Implement Python 3.11+ profile dispatch, preparation, build, discovery, case/seed filters, watchdogs and fail-closed result aggregation in `tools/validate.py`. Emit all contract evidence fields, hashes, traces, failed audio and reruns via `tools/evidence.py`.

## Phase 2 — Foundation blocking all stories

### Prove the measurements

- [X] T006 [P] Add negative controls for shifts, gain, pitch, decay, missing hits, random imbalance, silence, clicks and runaway growth in `tests/integration/test_comparison.py`.
- [X] T007 [P] Add independent renderer reproducibility and safety reproducers for the release boundary, short holds, shifts, phase conversion, tables, pitch and zero overlap in `tests/core/ReferenceSafety.cpp`.
- [X] T008 [P] Define factory, parameter, bus, invalid setup, latency, tail, connection and stopped-state probe assertions in `tests/integration/ModuleContract.cpp` and native discovery expectations in `tests/integration/test_probe.py`.
- [X] T009 [P] Specify saturation, generation coherence, forbidden callback operations, stalled consumption and instance isolation tests in `tests/core/Ownership.cpp`.
- [X] T010 Create H/T/P/A generators, channel maps, prefill, tail ranges and seed/pre-roll traces in `tests/fixtures/generate.py`. Include original alternating words and rhythmic vocals in `tests/fixtures/phrase.wav` with time codes, rights and hashes in `tests/fixtures/provenance.json`.
- [X] T011 Build the isolated upstream renderer in `tools/reference/main.cpp` per research §2, logging cadence, completed searches and seeds 1, 42 and 3735928559. Sanitize before accepting renders and document minimal patches, pristine comparisons and review in `tools/reference/audit.md`.
- [X] T012 Implement M and X including independent resampling, fixed alignment, original-level windows, core and module onset measures and randomized matched listening excerpts in `tools/compare.py`. Seed `tests/differences.md` with all contract departures and research safety and timeout differences.
- [X] T013 Implement actual class loading, validator count and diagnostic checks, queue traces, variable partitions, deterministic render capture and callback traps in `tools/host/ModuleHost.cpp` and `tools/host/CallbackGuard.cpp`. Verify T008 against the missing effect.

### Shared processor and host probe

- [X] T014 Define per-instance defaults and lifecycle ownership in `src/engine/Session.h` using [`Session.active Sound`](data-model.md#session-and-sound), [`Session.Return point`](data-model.md#session-and-sound), [`Session.bypass`](data-model.md#session-and-sound), [`Session.generation`](data-model.md#session-and-sound), [`Session.recovery reason`](data-model.md#session-and-sound) and [`Sound.mode`](data-model.md#session-and-sound), [`Sound.quality`](data-model.md#session-and-sound), [`Sound.nine normalized values`](data-model.md#session-and-sound), [`Sound.Freeze`](data-model.md#session-and-sound), [`Sound.held Capture`](data-model.md#session-and-sound).
- [X] T015 Implement pre-touched bank reservation, sealed generations, bounded detach, reader pinning, command backpressure and latest-display mailbox in `src/engine/Exchange.cpp` per [ownership](data-model.md#ownership-under-load). Force saturation and verify progress and recovery.
- [X] T016 Register the contract FUIDs, category and stable parameter conversions in `src/vst3/Factory.cpp` and `src/vst3/Controller.cpp`. Implement negotiated stereo processing, aligned original, infinite tail and lifecycle in `src/vst3/Processor.cpp`.
- [X] T017 Wire a minimal editor, versioned message echo, gesture, bypass and initial settings round trip for the native probe in `src/editor/Editor.cpp`, `src/vst3/Connection.cpp` and `src/engine/StateCodec.cpp` using the v1 live layout. Verify the staged bundle with the SDK.
- [X] T018 Automate isolated OpenStudio insertion, actual parameter queues, message delivery, bypass versus suspension, save/reopen and export in `tools/host/openstudio.py`. Verify candidate identity, device settings and routing, restore settings and log limitations in `artifacts/probe/summary.txt`.
- [X] T019 Measure conversion and simultaneous stereo transform peaks at 96 kHz/64 against plan budgets in `tools/host/ScheduleProbe.cpp`. Record the bounded work schedule and any required subdivision in `artifacts/probe/schedule.json`. Probe the [short-fragment schedule](plan.md#qualification-matrix-and-budgets) at every rate before committing to the DSP schedule. [Mac results and limits](../../tools/host/schedule.md#mac-feasibility-decision--2026-12-16).

**Checkpoint** — Resolve failed measurement or host prerequisites before relying on them. A probe cannot qualify a DAW journey.

## Phase 3 — User Story 1 — Catch a sound and play it (P1, MVP)

**Goal** — Hear the default granular layer, isolate a word and reshape it live.

**Independent test** — In OpenStudio play alternating words, freeze fully wet, move Position, Size and Pitch, then release. Confirm both initial layers, held-only audio, single starts at center Density, blend changes and return of new words.

### Tests first

- [X] T020 [P] [US1] Add G1–G4 reference comparisons and R1–R3 empty, centered and 60-second drain cases in `tests/core/Granular.cpp`, including density and texture boundaries, pitch limits and per-seed overlap. Include engine reset with pending starts and active tails, plus G3 bursts at and above capacity.
- [X] T021 [P] [US1] Add G1–G4 and R1–R3 built-module and editor assertions plus R5 bypass marker, delay, dry and resumed-tail comparisons in `tests/integration/Granular.cpp`.
- [X] T022 [P] [US1] Cover edge ordering, interpolation, repeated highs, flushes, partition invariance, dense and malformed queues, rapid bypass and dual-instance isolation in `tests/integration/Automation.cpp`. Exercise several presses in 1 ms, repeated highs, exact voice capacity, excess requests, no delayed burst and recovery on the next press across different partitions.

### Implementation

- [X] T023 [US1] Adapt audited DSP primitives and tables with original notices in `src/dsp/Clouds.cpp`. Initialize and clear independent memory and preserve RNG sequence in `src/engine/Runtime.cpp` per [`Runtime.active capture storage`](data-model.md#session-and-sound), [`Runtime.RNG`](data-model.md#session-and-sound), [`Runtime.current gate`](data-model.md#session-and-sound), [`Runtime.voices`](data-model.md#session-and-sound), [`Runtime.phase`](data-model.md#session-and-sound), [`Runtime.sweep`](data-model.md#session-and-sound), [`Runtime.delay`](data-model.md#session-and-sound), [`Runtime.filter`](data-model.md#session-and-sound), [`Runtime.effect memory`](data-model.md#session-and-sound), [`Runtime.resampling state`](data-model.md#session-and-sound), [`Runtime.clock`](data-model.md#session-and-sound).
- [X] T024 [US1] Implement standard stereo ring, guard rebuild, silent unwritten reads, freeze pinning and release crossfade in `src/engine/Capture.cpp` per [`Capture.kind`](data-model.md#capture), [`Capture.quality`](data-model.md#capture), [`Capture.valid extent`](data-model.md#capture) and [`Audio.next-write head`](data-model.md#capture), [`Audio.valid frame count`](data-model.md#capture), [`Audio.interpolation guard samples`](data-model.md#capture). Implement engine reset in `src/engine/Engine.cpp` using the runtime reset from T023. Restore processing defaults, invalidate active capture and clear voices, pending events, feedback, reverb and conversion history. Expose Reset through the existing processor command path for R1. Require zero output with silent input from the compensated boundary.
- [X] T025 [US1] Implement rational clock, polyphase conversion, quantum assembly and fixed dry/wet alignment in `src/engine/Clock.cpp`. Verify impulses and near-Nyquist sweeps at every rate.
- [X] T026 [US1] Translate bounded host queues in `src/vst3/Events.cpp` and schedule continuous segments, ties, edges, flushes and overflow recovery against the audio clock in `src/engine/Scheduler.cpp` per [`Performance.DAW-owned ordered parameter points with sample offsets`](data-model.md#session-and-sound), [`Performance.per-ID previous values`](data-model.md#session-and-sound), [`Performance.pending handoff bits`](data-model.md#session-and-sound). Preserve ordered Trigger edges in fixed storage across quantum and block boundaries per the [burst rules](contracts/host-editor.md#trigger-bursts).
- [X] T027 [US1] Port source grain scheduling, start selection, duration limits, pitch, windows, panning and diffusion in `src/dsp/Granular.cpp`. Compare raw core traces before conversion. Service ordered presses up to the quality limit, count and discard excess requests without stealing or deferring, then verify G3 saturation and recovery against T020 and T022.
- [X] T028 [US1] Port wet gain, soft conversion, blend curves, feedback suppression, Freeze-dependent reverb and decay in `src/dsp/Effects.cpp` and verify G4 and R3.
- [X] T029 [US1] Connect processing and time-aligned bypass in `src/vst3/Processor.cpp` and `src/engine/Engine.cpp`. Pause wet state, preserve queued output, exclude bypass-only edges and keep fully dry processing active. Connect the clock, scheduler and effects from T025–T028 to T024 reset and rerun R1 through the module.
- [X] T030 [US1] Expose granular controls, separate blends, unison reset, Freeze and momentary Trigger with ownership-aware release, empty and center hints in `src/editor/Controls.cpp`. Wire host edit lifetimes in `src/vst3/Controller.cpp`.
- [X] T031 [US1] Drive the MVP independent test and R5 in `tools/host/openstudio.py` and retain passing core, staged module and native comparisons in `artifacts/mvp/results.json`.

## Phase 4 — User Story 2 — Discover a sound through play (P1)

**Goal** — Play visible history with two axes and recover a marked sound.

**Independent test** — On a drum loop select a hit, lengthen it, freeze, mark, vary and recall twice. Match read traces, held hashes and values, then verify staggered automation resumes without edits and reset preserves the point.

### Tests first

For T033–T034 exercise R7 on the live and standard stereo Granular formats available in US2. Keep the remaining variants in the release manifest. Add spectral boundary tests in T048a and rerun the complete corpus through the core and module in T051.

- [X] T032 [P] [US2] Add E1, E2 and E4a Granular gesture, overlay, focus, non-color status, editor stall and reopen assertions through the bundle in `tests/integration/History.cpp`.
- [X] T033 [P] [US2] Build S streams and the R7 corruption corpus in `tests/fixtures/sessions.py` and test v1 bounds, both halves, atomic failure and concurrent reads in `tests/core/State.cpp`.
- [X] T034 [P] [US2] Add E3, E5 and R7 module cases in `tests/integration/Recall.cpp` for live and held points, repeated recall, reset, canceled loss, busy/stale commands, lane equality and visible recovery.

### Implementation

- [X] T035 [US2] Implement immutable mark replacement and atomic live/frozen recall in `src/engine/Commands.cpp` per [`Return point.marked Sound`](data-model.md#session-and-sound), [`Return point.frozen content by immutable reference in memory`](data-model.md#session-and-sound). Clear obsolete events, readers and pipeline tails and implement per-ID next-event handoff in `src/engine/Scheduler.cpp`. Integrate T024 reset with point ownership. Preserve the marked sound and host bypass.
- [X] T036 [US2] Extend `src/engine/StateCodec.cpp` with checked little-endian envelope, CRC, exact lengths, private dual-sound validation and audio reconstruction per [state](contracts/state.md). Reject unsupported content atomically and latch recovery until acknowledged.
- [X] T037 [US2] Publish processor-derived snapshots in `src/engine/Display.cpp` per [`Display.generation`](data-model.md#session-and-sound), [`Display.input/output peaks`](data-model.md#session-and-sound), [`Display.envelope bins`](data-model.md#session-and-sound), [`Display.valid range`](data-model.md#session-and-sound), [`Display.actual selection`](data-model.md#session-and-sound), [`Display.voice markers`](data-model.md#session-and-sound), [`Display.tap state`](data-model.md#session-and-sound), [`Display.mode`](data-model.md#session-and-sound), [`Display.quality`](data-model.md#session-and-sound), [`Display.values`](data-model.md#session-and-sound), [`Display.Freeze`](data-model.md#session-and-sound), [`Display.point status`](data-model.md#session-and-sound), [`Display.notices`](data-model.md#session-and-sound). Implement bounded polling, reopen refresh, sequence and identity checks and all command outcomes in `src/vst3/Connection.cpp`.
- [X] T038 [US2] Render newest-right history, capacity, effective selection, moving grain reads, axes, meters and latched status in `src/editor/History.cpp`. Map hit positions using actual read limits.
- [X] T039 [US2] Pair both host gestures with matching times and supported grouping in `src/editor/Gestures.cpp`. Support independent keyboard edits, effective values and hover/focus listening hints in `src/editor/Controls.cpp`.
- [X] T040 [US2] Add Mark, Recall, Reset, empty and recovery states and held-loss confirmation in `src/editor/Editor.cpp`. Synchronize dirty state and controller generation without automation writes in `src/vst3/Controller.cpp`.
- [X] T041 [US2] Exercise E1–E3, E4a and E5 in `tools/host/openstudio.py` including before/after lane comparison. Pilot U1/U2 launch, reset, timing, anonymized logs, prompts and response capture in `tools/study.py` without counting pilot results.

## Phase 5 — User Story 3 — Reinterpret the same phrase (P2)

**Goal** — Play the three alternate voices and trade fidelity for history length.

**Independent test** — Compare the rhythmic vocal, pulses and chord against the reference across all qualities. Check triggered sweeps, free and tapped loops, frozen spectral glitch, visible clears and recovery of marked material.

### Tests first

- [X] T042 [P] [US3] Add V1–V3 raw reference cases in `tests/core/Voices.cpp` including 250/500 ms sweeps, filter and diffusion curves, pitch behavior, held gates, bank selection and hop timing.
- [X] T043 [P] [US3] Add V1–V4, E4b and R4 module and editor transition cases in `tests/integration/Voices.cpp` covering every pair, real changes versus reselection, canceled confirmations, automation and point recovery. Verify ordered bursts in both time modes and Spectral gate state across partitions.
- [X] T044 [P] [US3] Test V2 and C5 expiry from taps and point restoration at every quality in `tests/core/Timing.cpp`, including Freeze, bypass, compatible mode excursions, free timing recovery and tail isolation.

### Implementation

- [X] T045 [US3] Implement quality-specific capacities, grain counts, mono folding, internal reduction and µ-law in `src/engine/Capture.cpp` per [`Quality.Quality ID`](data-model.md#capture), [`Quality.Internal audio`](data-model.md#capture), [`Quality.Channels`](data-model.md#capture), [`Quality.Ring frames per channel`](data-model.md#capture), [`Quality.Max grains`](data-model.md#capture), [`Quality.Usable tap frames`](data-model.md#capture), [`Quality.Tap expiry in seconds`](data-model.md#capture), [`Quality.Spectral banks per channel`](data-model.md#capture). Verify actual history boundaries with tags. Repeat G3 capacity and recovery checks at every quality.
- [X] T046 [US3] Implement enabled-time tap accounting, expiry, compatible retention and recall initialization in `src/engine/Timing.cpp` per [`Timing.active Looping Delay interval`](data-model.md#capture), [`Timing.learned Stretch sweep duration`](data-model.md#capture), [`Timing.elapsed counters`](data-model.md#capture), [`Timing.sweep cursor`](data-model.md#capture), [`Timing.loop playhead`](data-model.md#capture).
- [X] T047 [P] [US3] Port bounded correlation, interval sweeps, independent pitch and dedicated shifter storage in `src/dsp/Stretch.cpp`.
- [X] T048 [P] [US3] Port slewed free delay, tapped repeats, frozen start, length, speed and synchronized pitch behavior in `src/dsp/LoopingDelay.cpp`.
- [X] T048a [P] [US3] Derive the v1 bound for [`Spectral.magnitudes`](data-model.md#capture) from the audited transform. Add independent extreme reference fixtures under `tests/fixtures/` and run failing R7 boundary tests in `tests/core/SpectralBounds.cpp` before implementing spectral processing or decoding. Document the derivation, fixtures and approved numeric limit with binary32 bits in `specs/001-clouds-vst/data-model.md` and `specs/001-clouds-vst/contracts/state.md`.
- [X] T049 [US3] Implement scheduled analysis and resynthesis, bank interpolation, warp, pitch, refresh, phase randomness, level shaping and gate glitch in `src/dsp/Spectral.cpp` per [`Spectral.magnitudes`](data-model.md#capture), [`Spectral.validity mask`](data-model.md#capture), [`Spectral.phase increments`](data-model.md#capture), [`Spectral.canonical starting phase`](data-model.md#capture), [`Spectral.synthesis phase`](data-model.md#capture).
- [X] T050 [US3] Integrate shared time-mode diffusion and filtering in `src/dsp/Effects.cpp` and apply compatible reader resets, destructive switches, equal-offset precedence and timing invalidation in `src/engine/Engine.cpp`.
- [X] T051 [US3] Extend held recall and v1 codec in `src/engine/StateCodec.cpp` and `src/engine/Commands.cpp` for all qualities, timing, spectral mask and tested magnitude bounds, initial phases and cleared overlap. Verify the R7 recomputed-CRC cases from T033. Enforce T048a’s inclusive bound on both sounds. Run all R7 magnitude boundaries, including invalid marked-only content, and verify extreme valid reference outputs round-trip and resynthesize safely.
- [X] T052 [US3] Add nonautomatable quality selection, all mode edits, confirmation rechecks, persistent clear reasons, inactive hints and tap status in `src/editor/Controls.cpp`. Draw sweep, loop and spectral overlays in `src/editor/History.cpp`.
- [X] T053 [US3] Run all voice comparisons, verify E4a and E4b across the completed editor and automate the independent mode journey in `tools/host/openstudio.py`. Preserve M/X findings and timeout differences in `tests/differences.md`.

## Phase 6 — User Story 4 — Keep the performance in a DAW project (P2)

**Goal** — Preserve two independent sounds, recorded gestures and export with the editor closed.

**Independent test** — Record a diagonal drag, Freeze and mode changes, save two distinct holds and points, quit and reopen on silence, bypass one instance, replay and export including tails. Compare automation and sound. Repeat on Zeus in Phase 7.

### Tests first

- [X] T054 [P] [US4] Add D1–D3 and R6 actual-module replay, transport, reactivation, in-place, silence flags, stalled editor, processor order and offline equivalence in `tests/integration/Project.cpp`.
- [X] T055 [P] [US4] Add state contract cases for active and stopped round trips, overlapping saves, controller agreement, R7 rejection and C5 restored timing and clean readers in `tests/integration/ProjectState.cpp`.
- [X] T056 [P] [US4] Define native D1–D3, E5 and C5 assertions for actual queues, dual holds, reversed save order, bypass isolation, identical lane data and unnormalized exports in `tests/integration/test_daw.py`.

### Implementation

- [X] T057 [US4] Implement coherent component save, full validated load, inactive read-after-write and controller mirroring in `src/vst3/Processor.cpp` and `src/vst3/Controller.cpp`. Restore saved bypass and point, start live history empty and prevent synthetic edits.
- [X] T058 [US4] Rebase offsets on transport changes, rebuild conversion outside processing and preserve held banks and timing across setup changes in `src/engine/Engine.cpp`. Wire prefetch and offline replay with editor-independent tails in `src/vst3/Processor.cpp`.
- [X] T059 [US4] Implement reusable native project cycles and playback/export comparisons in `tools/host/journey.py`. Drive OpenStudio recording, close/reopen and WAV export in `tools/host/openstudio.py`. Check C5 from last tap and both restoration paths at every quality with and without bypass.
- [X] T060 [US4] Implement versioned compatibility replay in `tools/compat.py` and generate provisional `tests/compat/v1/manifest.json` indexing canonical identities, normalization, lane traces, binary examples and expected audio for every state contract variant. Require prior loads and migration tests on format changes.
- [X] T061 [US4] Run the Mac host profile via `tools/validate.py` and check D1–D3, E5, R6–R7 and C5 observations in `artifacts/mac-host/results.json` before candidate qualification.

## Phase 7 — Polish and cross-cutting qualification

- [X] T062 [P] Add rejection tests for incomplete matrix coverage, missing telemetry, budget violations, unreviewed baselines, stale manual evidence and failed retries in `tests/integration/test_release.py`. Reject omitted short-fragment sizes and per-size timing violations even when nominal cells pass.
- [X] T063 [P] Inventory Zeus, native Windows 11 x64 toolchain, audio device and Live edition, build, save and export capability in `artifacts/zeus/inventory.json`. Check the designated Mac identity in `artifacts/mac/inventory.json`.
- [X] T064 [P] Document validated runner usage, evidence locations and troubleshooting in `specs/001-clouds-vst/quickstart.md` and package audited dependency notices from `THIRD_PARTY_NOTICES.md` via `cmake/Stage.cmake`.
- [X] T065 Generate the complete plan matrix and C7 coverage in `tools/matrix.py`. Add extended validator checks, 100 load/unload cycles, leak checks, native callback traps, concurrency stress, Mac address/undefined and separate thread sanitizers and Windows address diagnostics in `cmake/Diagnostics.cmake` and `tools/host/ModuleHost.cpp`.
- [X] T066 Implement uninstrumented Release pacing and C6 workloads in `tools/host/Benchmark.cpp` and `tools/host/journey.py` including cold calls, warm-up, per-cell sampling, serial pairs, synchronized peaks, 30-minute stress, editor churn, saves, watchdog, tagged continuity and device dropout telemetry. Run the separate short-fragment splits from the plan at each supported rate and report each actual frame count separately.
- [X] T067 Enforce every absolute and regression budget from [plan](plan.md#qualification-matrix-and-budgets) in `tools/budgets.py` including normalized p99 and worst times, memory growth, leaks, latency and separate offline throughput. Reject missing or mismatched evidence. Apply actual-frame limits to each fragment, enforce separate per-size budgets for single and paired calls and keep offline fragment results separate.
- [X] T068 Build the native MSVC v143 candidate on Zeus via `tools/validate.py`. ~~Implement Live UI automation in `tools/host/live.py`~~ Descoped by the owner on December 19: Windows gets the fast profile plus a manual Live smoke check (see quickstart). Full coverage runs on the Mac.
- [ ] T069 Wire fast change checks, scheduled full runs and release aggregation into `tools/validate.py` and `ci/validate.py` with identical case manifests and preserved failure history. Verify filtered, incomplete and stale reports cannot qualify.
- [ ] T070 Collect three clean runs per cell for new baselines, retain raw results and obtain review of medians under `tests/baselines/v1/mac-arm64/manifest.json` and `tests/baselines/v1/windows-x64/manifest.json`. Document differences before any replacement.
- [ ] T071 Cross-load Mac and Zeus outputs in both directions via `tools/compat.py`. Verify every v1 fixture, lane and render and freeze the reviewed corpus in `tests/compat/v1/manifest.json` before release.
- [ ] T072 Run full on this Mac and native Zeus for the same source and locks via `tools/validate.py`. Require all module cells, both native settings, ten consecutive C5 cycles at 48 kHz/128 per DAW, C6 at 96 kHz/64 in each harness and DAW, C7 and separate diagnostic and timing reports.
- [ ] T073 [P] Conduct counted U1/U2 on stable inputs via `tools/study.py` with five newcomers including two or more practicing artists. Record uncoached recognition, timed results, ratings and reusable gestures against SC-001/002 in `artifacts/study/results.json`. Repeat on contract invalidation.
- [ ] T074 [P] Resolve every X flag or ambiguity using the contract question and independent two-listener comparisons. Record musical rationale, measured delta, evidence, reviewer and disposition for each departure in `tests/differences.md`. Reopen affected reviews when inputs change.
- [ ] T075 Run the quickstart release profile on the Mac via `tools/validate.py`. Have the release owner verify matching builds, complete coverage, compatibility, reviews, constitution evidence and resolved failures in `artifacts/release/summary.txt`. Block release on any outstanding item.

### Beads tempo sync and scatter, December 19

Outside the original task list: parameters 113–116 (Sync and Position, Size
and Pitch scatter) and component state version 2, described in
`BEADS_UPDATE.md` and `contracts/state.md`. Version 1 streams load unchanged
and the version 1 compatibility corpus still replays bit-exactly. Mac fast
and host profiles pass. A version 2 compatibility corpus is still needed
before release (T071).

Later the same day: Tape (117) and Feedback boost (118), component state
version 3. Version 1 still replays bit-exactly; Mac fast and host and Zeus
fast profiles pass.

Then the grain Envelope (119), component state version 4, completing the
five Beads items. Mac fast and host and Zeus fast profiles pass. Cut the
release corpus (T071) at version 4.

### Qualification checkpoint, December 17

T063 remains open. The Mac identity matches and Zeus now has the approved
v143 tools, CMake and AddressSanitizer. The existing Live session was left
untouched. Saving and exporting a disposable Set remain unverified.

T066 stopped at the first 96 kHz 1+63 split. See the [production timing
report](../../tools/host/schedule.md#t066-production-timing-failure-december-17)
and `artifacts/mac/fragments/first.json`. Both parts exceeded the existing
budgets. No later qualification or release decision has been made.

The [incremental Spectral rerun](../../tools/host/schedule.md#t066-incremental-spectral-rerun-december-17)
passed both p99 limits and the 63-frame peak limit with zero late periods.
The one-frame peak was 18.417 µs against 3.646 µs allowed, with two deadline
misses. See `artifacts/mac/t066/bounded-clock/trial.json`. Keep T066 open
and profile cold setup and Position and Freeze events before resuming the
matrix. No timing limit changed.

The [Release rerun after event profiling](../../tools/host/schedule.md#t066-release-rerun-after-event-profiling)
removed both deadline misses on the 96 kHz single-instance 1 + 63 split.
The cold call fell to 1.417 µs. Six one-frame calls exceeded 3.646 µs,
including a 9.125 µs Position edit. Three carried no edit. T066 remains
blocked at the original peak limit. See `artifacts/mac/t066/events-96k-single/trial.json`.

The [pass-through control and system trace](../../tools/host/schedule.md#t066-pass-through-control-and-scheduling-trace)
showed no scheduling transition overlapping the four diagnostic spikes.
After moving the mix and dry writes to job service and correcting startup
page reads, the 96 kHz 1 + 63 Release rerun still failed six one-frame
peaks (4.084 µs worst, 3.646 µs allowed). Zero deadlines were missed.
Keep T066 open. See `artifacts/mac/t066/startup-96k-single/trial.json`.

The [CPU counter and cache rerun](../../tools/host/schedule.md#t066-cpu-cycles-and-l1-data-cache-december-17)
reduced the observed one-frame peak violations to two. Cold entry took
4.542 µs and a Position edit took 3.709 µs against the same 3.646 µs limit.
Both p99 checks and the 63-frame peak passed. No deadlines were missed.
T066 remains open. See `artifacts/mac/t066/direct-96k-single/trial.json`.

The [cold entry and Position rerun](../../tools/host/schedule.md#t066-cold-entry-and-position-edits-december-17)
passed the [Mac real-time fragment sweep](../../tools/host/schedule.md#t066-mac-real-time-fragment-sweep)
on the inlined build. All 42 cells passed with no deadline misses or late
periods. Cold entry took 2.000 µs and Position peaked at 3.417 µs for the
96 kHz single-instance 1 + 63 split. Its 3.542 µs maximum leaves 0.104 µs
margin. Preserve the failed intermediate run. See
`artifacts/mac/t066/inline-96k-single/sweep.csv`. T066 remains open for
the other workloads, including C6 stress and host telemetry.

The [Mac C6 stress runs](../../tools/host/schedule.md#t066-mac-c6-stress-and-native-telemetry)
completed 30 minutes each at 96 kHz/64. Harness timing passed with zero
misses. Native monitor continuity passed and reported device xruns stayed
at zero, but OpenStudio counted 697 and 652 busy skips on the effect
tracks and lacked callback timing. Keep T066 open. See
`artifacts/mac/t066/c6/stress01/timing.json` and
`artifacts/mac/t066/c6/native30/native.json`.

The [native save investigation](../../tools/host/schedule.md#t066-native-save-investigation)
located all observed skips in paired state reads during two 42-second
diagnostics. ARM CRC acceleration reduced the observed count from 19 to
7 per effect. T066 remains open for skips and missing callback timing.
The changed binary needs fresh qualification. See
`artifacts/mac/t066/c6/windows02/native.json`.

The [OpenStudio callback lock investigation](../../tools/host/schedule.md#t066-openstudio-callback-lock-and-timing)
reproduced skips with a copy-only monitor and measured 86.7% of timed
save work in JUCE packaging and XML under the processor lock. A separate
0.1.09 diagnostic build exposed callback durations and zero new deadline
misses across 63,079 callbacks. The designated Release still lacks timing
and skips effects during saves. T066 stays open. See
`artifacts/mac/t066/c6/{copy01,timing01,state01}/native.json`.

The [local OpenStudio patch and stress rerun](../../tools/host/schedule.md#t066-local-openstudio-save-fix)
moved XML and component encoding outside the VST3 callback lock and
aligned track state requests with transport advancement. The 30-minute
diagnostic recorded zero skips during 360 paired saves, one skip outside
the measured operations and three late callback arrivals. No processing
deadlines were missed. See `artifacts/mac/t066/c6/aligned-30/native.json`.
T066 remains open. The installed Release has not changed.

The [infinite-tail and callback arrival investigation](../../tools/host/schedule.md#t066-callback-arrivals-and-infinite-tails)
reproduced the likely skip mechanism under controlled reset contention.
Core Audio logged three overloads during display wake. The patched
diagnostic host preserved infinite tails and the rerun inhibited idle
sleep. In 30 minutes at 96 kHz/64, 2,700,237 callbacks yielded zero
skips, tail resets, late arrivals and processing misses. All 360 pairs
held independent captures. See `artifacts/mac/t066/c6/infinite-speakers-30/native.json`.
T066 stays open for designated-host qualification and track execution
evidence. The prior failures remain archived.

The [serial timing investigation](../../tools/host/schedule.md#t066-serial-track-timing)
found that OpenStudio's parallel counters exclude hosted VST3 tracks.
The private host now records every serial call. The first timed run
exposed two streaming misses and a save outside Freeze. After early
read-ahead and shorter polling near saves, the 30-minute diagnostic
covered 8,100,366 calls with zero late finishes, skips, arrival gaps or
concealments. All 360 pairs held independent audio. See
`artifacts/mac/t066/c6/serial-window-30/native.json` and `check.log`.
T066 remains open for designated Release qualification and remaining
matrix work. Preserve the failed `serial-30` run.

The [snapshot-free Release run](../../tools/host/schedule.md#t066-openstudio-release-without-diagnostic-snapshots)
passed C6 stress on a local OpenStudio Release candidate with cumulative
playback counters. Over 2,700,170 measured callbacks there were no
processing misses, late arrivals, skips or concealments. All 360 held
pairs were independent. The installed 0.1.09 Release lacks timing and
skip evidence through its compact API. T066 stays open for the designated
host and the remaining matrix. See
`artifacts/mac/t066/c6/release-candidate-30/native.json`.

The [designated OpenStudio Release](../../tools/host/schedule.md#t066-designated-openstudio-release)
passed all seven host cases and a fresh snapshot-free native Mac C6 run.
All 2,700,168 measured callbacks completed on time with zero skips,
arrival gaps or concealments. All 360 held pairs were independent.
See `artifacts/mac/t066/c6/designated-30/native.json`. The host identity
blocker is resolved. Keep T066 open for remaining matrix work.

The [Mac module sweep and retries](../../tools/host/schedule.md#t066-mac-module-matrix-december-18)
exercised 960 nominal and 42 split cases in each processing mode on
Cumulus `cf6be14b…`. All 1,002 matched audio fingerprints agreed,
and the current 30-minute harness passed. Fixed host buffer reuse and
moved pacing to a dedicated thread. All 15 failed nominal cells passed
isolated retries. T066 stays open for the 96 kHz 1+63 single and pair
peak violations and a full clean run. Preserve the earlier failures,
including the paired 63+1 peak that passed on repeat. See
`artifacts/mac/t066/matrix-mac-01/summary.json` and
`artifacts/mac/t066/matrix-work/retries.json`.

### Budget enforcement, December 18

T067 is complete. `python3 tools/budgets.py <trial> --memory <json> --baseline <json>`
scores a full `tools/host/performance.py` trial against every absolute limit
(per actual frame count, per side and per single, second and pair scope),
the memory caps, adapter latency and live/offline fingerprint agreement,
then against a reviewed baseline (+10% p99, +15% maximum, +5% owned memory,
+10% offline seconds per audio second, unchanged latency). Offline results
are reported separately. Filtered, incomplete, errored, mismatched or
unbaselined evidence fails. `tests/integration/test_budgets.py` covers each
rejection; the intended first failure is in `artifacts/red/t067-budgets.log`.
Scoring `matrix-mac-01` reproduces its 19 recorded failures and additionally
reports the missing memory evidence and baseline.

The remaining 96 kHz one-frame peaks in `matrix-pilot-04` and `matrix-mac-04`
are isolated (1–3 per 105,000 calls, median 0.04 µs, no step or edit
correlation). Whether the short-split peak is judged per fragment or per
64-frame period is awaiting the owner's decision. No limit has changed.

### Zeus save and export, December 18

T063 is complete. Live 12 Suite was running in Zeus console session 1. An
interactive scheduled task registered over SSH saved a disposable Set and
exported a 44.1 kHz/16-bit stereo WAV from it. See `artifacts/zeus/inventory.json`
and `artifacts/zeus/t063/`. The helper `run.ps1` runs a script in the desktop
session and the scripts refuse to type unless Live owns the foreground window.
The owner later descoped Live automation from T068 (see below).

The owner shortened the scheduled Mac matrix to 2 s warm-up and 10 s
measured per real-time cell (`performance.py --seconds 2,10`, about 3.5 h).
`matrix-mac-05-stopped` holds the first three cells of the abandoned 70 s run.
The short sweep is `matrix-mac-06`.


### Windows build and smoke scope, December 19

The MSVC v143 build on Zeus passes the fast profile (`artifacts/zeus/t068/`).
Windows-only fixes: Winsock for the guard checks, the guard DLL beside its test
executables, binary stdout for reference renders, and a shared exchange bank
size. Reduced stereo needs 2 × 65400 bytes, so the old 130784-byte bank was
overrun by 16 bytes on save and load (`artifacts/red/capture-bank-size.log`).
The bank is now `bankBytes` (130800), derived from the quality table. The
held-capture format and sound are unchanged. The Ownership trap self-check is
skipped on Windows. `callback_traps` covers detection there.

The owner decided that Zeus gets manual smoke checks only, not scripted Live
coverage. Full coverage stays on the Mac. Windows rows in T070–T072 are limited
to the fast profile and the manual Live smoke check until the owner says otherwise.

### Factory presets, December 19

The owner asked for presets. A Preset menu in the editor header loads one of ten
factory presets from `src/editor/Presets.h`. They cover all four modes. A preset
sets Mode and the nine dials as one grouped edit, so hosts can record or undo it.
It leaves quality, Freeze and held audio alone. Choosing a preset that crosses
into or out of Spectral while frozen asks for confirmation, like the mode buttons.
The menu shows the matching preset name, or Custom once a dial changes.
The editor test covers both paths (`artifacts/red/editor-presets.log` is the
failure before the change). The publisher is now Malevolent Gods. The Windows
build also writes a single-file `build/dist/Cumulus.vst3` for release.

### Intermittent host recall check, December 19

One Mac host run failed "Missing source tag 330 Hz in active". The journey's last
Freeze click is recorded in touch mode. On release, OpenStudio returns the Freeze
lane to 0, so Freeze drops for 1–25 blocks and capture resumes for about 0.6 s.
That is less than one capture length, so the held audio joins two recordings with
a time gap. Every retained run since December 17 shows this. The tag check failed
only when the gap's phase offset cancelled the tone. The plug-in followed its
automation correctly. `ProjectJourney.js` now plays 1.25 s after the click, so
the capture refills completely (1.28–1.39 s measured). Five consecutive host
runs passed.

### User presets, December 19

The Preset menu now ends with a User submenu and Save preset…. User presets are
small text files (`*.cumulus-preset`: header `Cumulus preset v1`, the mode, and
the nine normalized dials) in `~/Library/Audio/Presets/Malevolent Gods/Cumulus/User`
on macOS and `%APPDATA%\Malevolent Gods\Cumulus\Presets\User` on Windows.
`CUMULUS_PRESET_DIR` overrides the folder for tests. The folder is rescanned
each time the menu opens. Hidden, linked, oversized or malformed files are
skipped. Saves are written to a temporary file and renamed into place. Replacing
an existing name needs a second click. Loading follows the factory rules: one
grouped edit, and confirmation before crossing Spectral while frozen. The layout
follows marbls-vst. That code is AGPL, so none of it was copied. Tests are
`preset_files` (`artifacts/red/preset-files.log`) and the editor test
(`artifacts/red/editor-user-presets.log`).

```text
Setup → Foundation → US1 → US2 → US3 → US4 → Qualification
                    └───────────↑
```

US1 supplies audio and automation. US2 adds the editor and recall needed for V4. US3 also uses US1 directly and supplies the modes and timing needed for D1 and C5. US4 integrates the project lifecycle. Run each independent test on a fresh fixture without relying on earlier session state. Recheck previous stories at each checkpoint.

## Parallel examples

| Phase | Independent work after the preceding checkpoint |
|---|---|
| Setup | T001 and T002 |
| Foundation | T006–T009 |
| US1 | T020–T022 split core, module and queues |
| US2 | T032–T034 split editor, codec and recall |
| US3 | T042–T044 split voices, transitions and timing. After T046 run T047, T048 and T048a together. Complete T048a before T049 |
| US4 | T054–T056 split playback, state and native expectations |
| Qualification | T062–T064 together. After T072 run T073 and T074 together |

## Implementation strategy

Demonstrate US1 after T031 as the smallest playable MVP. Add US2 for the complete P1 exploration workflow. Add US3 and US4 incrementally, keeping the Mac journeys green. Reserve native Windows work for Phase 7. A successful demo leaves the full release gate outstanding.
