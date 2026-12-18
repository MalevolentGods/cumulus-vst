# Implementation plan for Cumulus

**Spec Kit branch** `001-clouds-vst` · **Git branch** `main` · **Date** 2026-12-16 · [Feature specification](spec.md)

The repository has no commits yet. `.specify/feature.json` selects this feature independently of the Git branch. This plan ends at Phase 1 design. Source, validation commands and benchmark results are future deliverables.

## Summary

Build one stereo VST3 effect around a portable adaptation of the supplied Clouds DSP. Start with the default granular sound and a history surface that plays Position and Size together. Keep the other three voices, four recording qualities, frozen recall and host automation in the same processor. Test musical behavior against a separately built reference. Exercise the shipped module in a deterministic test host and in OpenStudio on this Mac. Use Ableton Live as the alternate qualification DAW for the Windows release checks on Zeus.

## Technical context

| Area | Decision |
|---|---|
| Language and build | C++20, CMake 3.25+, CTest, Python 3.11+ standard-library runner. Mac Xcode 27.3 / Apple Clang 21, CMake 3.27.6 and Python 3.15.2 observed. Windows Visual Studio 2022 x64 MSVC v143 with Windows 11 SDK. Record exact build identities. |
| Dependencies | [Pinned Clouds, stmlib, VST3 SDK 3.8.1 and VSTGUI](research.md). No application framework or runtime service outside the plug-in. |
| Storage | Per-instance bounded RAM. [Versioned component state](contracts/state.md) holds settings, one point and up to two held captures. Fixtures, reviewed baselines and compatibility inputs live in the repository. Generated evidence stays under `artifacts/`. |
| Testing | CTest native cases, independent console renders, SDK module host and validator, OS automation in OpenStudio and Ableton Live, separate safety and timing runs. [Acceptance map](contracts/validation.md) covers FR-001 through FR-016, every scenario, edge and SC-001 through SC-007. |
| Scope | One effect and editor, four modes × four qualities, nine continuous and three discrete musical lanes, separate host bypass. Stereo tracks including dual mono. No standalone product, other formats, firmware UI, alternate firmware, hardware I/O or cloud storage. |

## Constitution check

[Constitution v1.0.0](../../.specify/memory/constitution.md) applies in full. The entry review checks whether the approach can satisfy the principle. The design review checks whether there is an enforceable contract and a way to test it. Neither review constitutes runtime qualification.

| Principle | Before Phase 0 | After Phase 1 and required evidence |
|---|---|---|
| I. Real-time performance | Pass. Fixed memory, bounded event work and independent UI required. | Pass. [Ownership and fallback](data-model.md#ownership-under-load), [event bounds](contracts/host-editor.md#processing-and-automation-order), overload traps and the budgets below. |
| II. Host and session stability | Pass. Stable IDs, portable snapshots, native and module tests required. | Pass. [Wire validation and migration](contracts/state.md), D1–D3, C5–C7, R1–R7 and load/unload runs. |
| III. Musical fidelity | Pass. Pinned independent reference, repeatable seeds, transition and listening criteria. | Pass. [Source decisions](research.md), [M and X comparisons](contracts/validation.md#repeatable-fixtures-and-measurements), G1–G4, V1–V4 and difference register. |
| IV. Test-driven development | Pass. Headless and shipped-module failures precede each implementation. | Pass. Test order below, persistent regression fixtures and host checks for each exposed behavior. |
| V. Automated validation | Pass. Single local and CI entry point with failure artifacts and bounded manual review. | Pass. [Runner and evidence](contracts/validation.md), [quickstart](quickstart.md), human questions and invalidation rules for U1/U2 and X. |

No design exceptions or unresolved planning decisions. Host capabilities and proposed limits require measurement. Failure blocks the affected qualification, with no waiver implied by this plan.

## Qualification matrix and budgets

These are proposed v1 support limits and engineering budgets. Recheck machine identities and lock the exact OS, CPU, RAM, toolchain, audio interface/driver, buffer setting and host executable hash in each result.

| Target | Designated hardware and software | When |
|---|---|---|
| macOS 27.2 arm64 | This Mac, Mac17,15, Apple M5 Ultra, 36 CPU cores, 256 GiB, build 26B118. Native [patched OpenStudio 0.1.09 Release](research.md#designated-mac-host) from the project host cache. | Primary development, scheduled and release runs |
| Windows 11 x64 | Zeus, historical Ryzen 7 7800X3D and 64 GB RAM. Confirm current inventory before baselining. Ableton Live x64 is the alternate qualification DAW. Record the installed edition and build. | Final native build and full qualification, required before release |

- **Module matrix.** Cross 44.1, 48 and 96 kHz with 64, 128, 256, 512 and 1024 frames, stereo and dual-mono material on stereo buses, one and two isolated instances, all 16 mode/quality pairs, real-time and offline. Also run changing sizes, zero-frame flushes, short fragments down to one sample for correctness, in-place processing, silence, invalid setups and reactivation. The minimum supported nominal real-time block is 64. Measure every nonempty real-time call against its actual frame count.
- **Native DAWs.** Exercise insertion, gestures, capture, return, bypass, project recall and export at 48 kHz/128 and 44.1 kHz/256. Run ten consecutive C5 cycles per platform at 48 kHz/128, plus C5 timing cases at both settings. Run C6 at 96 kHz/64. Confirm actual delivered settings, input/output routing and candidate hash. Missing host support remains visible and blocks the affected result.
- **Timing workload.** Use optimized Release builds, normal IEEE behavior, no sanitizers or profiling hooks. Warm up for 10 s then measure 60 s per real-time matrix cell. (Owner, December 18, 2026: until further notice the scheduled sweep uses a short profile of 2 s warm-up and 10 s measured per cell, about 3.5 h per target, with live and offline fingerprints over the first 12 s; run `tools/host/performance.py --seconds 2,10`. The 60 s profile remains available.) Pace the module host to device deadlines. Measure single calls and both processors serially against one block interval. The 960 real-time cells take about 18 h 40 min per target including warm-up. Keep this sweep in scheduled and release runs. For C6 run an additional continuous 30 minutes in the harness and native DAW on each target. Loop P/H/T with independent held sources, near-maximal overlap, high feedback/reverb, synchronized spectral hops, switching modes and qualities, all lanes changing each block, Trigger bursts, Freeze, rapid bypass and concurrent saves. Open and close editors every 5 s and periodically stall display consumption. Include dense per-sample automation in harness stress. Capture wall-clock entry/exit around the module in the harness. In the DAW collect device callback/dropout telemetry and verify audio continuity with a tagged monitor track. Check for hangs via an independent watchdog.
- **Deadlines.** For `D = actual frames / sample rate`, require per-instance p99 ≤20% D and maximum ≤35% D, serial pair p99 ≤40% D and maximum ≤70% D. Reserve at least 30% for the host and other work. At 96 kHz/64, D is 666.67 µs, pair p99 ≤266.67 µs and max ≤466.67 µs. Report raw p99, worst block, normalized values and misses. Require zero observed deadline misses, dropouts, crashes, hangs or non-finite samples. Count cold calls for absolute limits even when excluding warm-up from baseline statistics.
- **Short fragments.** The minimum nominal real-time buffer is 64 frames. Apply the actual-frame p99 limits to every shorter nonempty real-time call. Judge the peak and deadline misses of a split against the whole 64-frame period: in each period the summed calls must stay within 35% of D for one instance and 70% of D for a serial pair, with D = 64 / sample rate, and never exceed D. (Amended December 18, 2026 by the owner: isolated one-frame peaks of 3.7–7.7 µs at random unedited steps, also seen at 2.4 µs in a pass-through control, are below the resolution of a 3.646 µs per-fragment peak on macOS.) In a separate harness run at each supported rate, split a nominal 64-frame block into `n` and `64 − n` frames for `n` in 1, 2, 4, 8, 16, 32 and 63. Vary split positions relative to internal processing boundaries, pending automation, capture transitions and scheduled spectral work. Use the timing workload's warm-up and measurement intervals for each split, with one instance and a serial pair. Report both parts by actual size, rate and instance count separately from the 960 nominal cells. A failed limit blocks qualification and requires investigation of the processing schedule. Check offline fragments separately for correctness and throughput.
- **Memory.** Cap owned processor memory at 16 MiB per instance including conversion, snapshots and scratch. Cap additional editor allocations at 32 MiB per open view and state at 512 KiB. Zero audio-thread allocations or frees. Measure retained allocations and private process bytes at matching warmed, closed-editor checkpoints. Allow ≤1 MiB private growth per instance over the 30-minute run and zero leaked objects after teardown.
- **Delay and export.** Fixed adapter latency ≤4 ms, nearest sample, reported and measured within one sample in every mode and quality. Keep musical delay separate. Measure offline renders independently in seconds per audio second with identical cues and tails. Compare sound using M and X. No real-time timing inference from export.
- **Regression.** Store `tests/baselines/v1/<target>/` by exact machine, environment and workload. With no historical baseline, generate a proposed baseline from the median of three clean passing runs per cell, retain all runs and require review before adoption. Absolute limits always apply. Thereafter allow at most +10% p99, +15% maximum callback time, +5% peak owned memory, +10% offline seconds per audio second and zero reported latency change at the same rate. Missing matching approved data blocks release. Show before/after evidence and obtain review for baseline, hardware or tolerance changes. A passing retry cannot clear an earlier failure.

## Delivery order

For every behavior, first add the smallest failing test and save the observed, intended failure. Implement enough to pass, refactor green, retain the case and run `fast`. Test host-facing changes through the actual bundle as well as the core. Attach results to review and block merging on failures.

1. **Prove the measurement path.** Fail on missing fixtures, mismatched pins, deliberately shifted timing, altered gain and missing validator results. Build the reference and runner. Test the empty module contract and latency, then make a minimal insert pass in OpenStudio. Probe native messaging, automation, bypass and state early. Benchmark conversion and stereo transforms at the smallest nominal block and on short fragments before committing to the DSP schedule.
2. **P1 sound.** Run G1–G4, R1–R3 and R5 against the headless core and module before adding each behavior. Bring up conversion, granular playback, capture, engine reset, dry alignment, transitions and effect controls. Retain inter-instance, rapid automation and lifecycle checks throughout.
3. **P1 exploration.** Fail E1–E3, E4a, E5 and state corruption cases first. Add the history surface, focus hints, gesture recording, immutable held material, point recall and the Reset control. Pilot the automated first-use setup. Run the counted study only with stable inputs.
4. **P2 voices and projects.** Drive V1–V4, E4b, R4, R6–R7 and D1–D3 from fixtures. Add Stretch, Looping Delay, Spectral, quality changes, portable recall and editor-closed export. Derive the v1 spectral magnitude limit before implementing spectral processing and decoding. Recheck E4a alongside E4b and check tap timing on every transition. Keep the Mac host journey green.
5. **Qualification.** Run full diagnostics and uninstrumented measurements separately. Complete the Windows build and Ableton Live journeys on Zeus, cross-load both platforms' fixtures, resolve listening questions and review U1/U2. The release owner verifies both reports, every difference and compatibility evidence for the candidate.

## Project structure

### Documentation for this feature

`specs/001-clouds-vst/` contains [spec.md](spec.md), this plan, [research.md](research.md), [data-model.md](data-model.md), [quickstart.md](quickstart.md) and contracts for [host/editor](contracts/host-editor.md), [state](contracts/state.md) and [validation](contracts/validation.md). Phase 2 task generation is separate.

### Planned source layout

```text
CMakeLists.txt
cmake/                 locked inputs, target overrides and bundle staging
src/
  dsp/                 audited source adaptations, modes and per-instance effects
  engine/              clock conversion, scheduling, capture pools and state codec
  vst3/                factory, processor, controller and host messaging
  editor/              VSTGUI history, gestures, controls and hints
tools/
  validate.py          local and CI entry point
  reference/           independent upstream renderer and reviewed portability patches
  host/                SDK module harness and native DAW drivers
tests/
  fixtures/            material, timelines, seeds and provenance
  core/                headless DSP, transitions, state and thread safety
  integration/         module, editor, host, lifecycle and performance cases
  compat/              immutable released sounds and lane manifests
  baselines/           reviewed target and workload measurements
artifacts/             generated bundles, reports, traces and failed comparisons
```

Keep DSP independent of VSTGUI and the SDK. Only the adapter translates host events. Build the reference separately so production changes cannot silently update expected audio.
