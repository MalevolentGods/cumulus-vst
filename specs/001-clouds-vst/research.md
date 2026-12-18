# Cumulus design decisions

Phase 0 · 2026-12-16 · [Feature](spec.md) · [Plan](plan.md)

## 1. Dependency and reference boundary

**Decision.** Use the supplied [eurorack revision](https://github.com/pichenettes/eurorack/tree/f4cfa7697095a28d292bff758beb51deb49b5a86/clouds) `f4cfa7697095a28d292bff758beb51deb49b5a86`. Resolve its empty `stmlib` gitlink to [e3bd7c9cc00e4364166f9905c0509b6ffd0535ec](https://github.com/pichenettes/stmlib/tree/e3bd7c9cc00e4364166f9905c0509b6ffd0535ec) in the build cache. Verify both trees and hashes of imported files. Leave the supplied checkout untouched. Preserve Emilie Gillet's copyright and MIT notices. Restrict imports to audited DSP, tables and required headers. Exclude AVR, hardware artwork, board drivers, STM libraries and serial tooling. Follow the [upstream naming guidance](https://github.com/pichenettes/eurorack/blob/f4cfa7697095a28d292bff758beb51deb49b5a86/README.md) and [stmlib notices](https://github.com/pichenettes/stmlib/blob/e3bd7c9cc00e4364166f9905c0509b6ffd0535ec/LICENSE).

**Rationale.** Verified local HEAD, clean Clouds inputs and gitlink. With the exact companion fetched into temporary storage, Apple Clang 21 accepted the ten non-driver translation units from `clouds/test/makefile` with `-std=c++20 -DTEST -fsyntax-only`. This checks parsing only. The upstream test main assumes an external recording and desktop-specific timing code.

**Alternatives considered.** Floating dependencies defeat repeatability. Building firmware adds device assumptions. Sharing one modified processor between reference and product masks regressions.

## 2. Independent render path

**Decision.** Build a separate console executable from upstream, one fresh process per fixture and seed. Zero-initialize the processor and both arenas (118784 and 65408 bytes per `clouds/clouds.cc`). Feed stereo signed 16-bit frames, 32 at a time at 32 kHz. Set mode and quality, prepare, then apply musical parameters directly at each quantum. Run `Process` and service `Prepare` between calls, including STFT work and bounded correlation searches. Record the exact service cadence, input, parameters and outputs. Verify search completion before consuming results. Bypass hardware CV smoothing and calibration in both comparisons.

**Rationale.** `dsp/granular_processor.cc` depends on foreground work outside its audio routine. `dsp/pvoc/stft.cc` consumes a completed hop in `Buffer`. [stmlib Random](https://github.com/pichenettes/stmlib/blob/e3bd7c9cc00e4364166f9905c0509b6ffd0535ec/utils/random.h) shares a static generator. The port uses its exact unsigned 32-bit recurrence per instance and preserves the call order. Run upstream in isolation to avoid order-dependent goldens.

**Alternatives considered.** A GUI recording cannot isolate seeds or sample offsets. Using unrelated grain algorithms loses the reference scheduler, windows, filters and gain law. Adapt a separately tracked copy in `src/dsp` and compare raw core renders before testing conversion and the built plug-in.

**Safety evidence.** Audit `audio_buffer.h` for the release read at index 256 and short-hold unwritten tail, `correlator.cc` for shifts by 32 at offset zero, and spectral phase conversions, table endpoints, pitch extremes and zero-overlap division. Use explicit wrap arithmetic, initialized spans and bounds. Give the pitch shifter its own 4096-word delay area apart from the correlator. Run sanitizers before accepting goldens. For undefined cases retain pristine source, record the reproducer, minimum reference-only patch, before/after evidence and review. Never tune the reference to match the port. Keep defined cases checked against pristine output.

## 3. Time, sound and capture

**Decision.** Keep the 32 kHz core, including the internal 2× reduction and µ-law storage at reduced quality. Use precomputed polyphase windowed-sinc conversion with rational phase counters, fixed rings and a 4 ms total adapter delay rounded to host samples. Budget 1 ms for frame assembly, at most 2 ms combined converter group delay and the balance for phase alignment. Measure the composite impulse response at each rate. Delay the unmodified host dry path in parallel. Apply the source crossfade tables, 1.2 wet gain and soft conversion to the mix, with transparent dry and bypass endpoints. Keep each effect's musical delay in the wet signal. Exercise impulses and near-Nyquist sweeps to expose imaging, delay and clipping.

**Rationale.** Changing core rate changes delay lines, feedback coefficients, pitch windows and scheduling. `audio_buffer.h` reserves eight interpolation frames per channel. `looping_sample_player.h` removes another 64 for crossfade, increments its counter even frozen and checks for expiry once per processing quantum. [Capture dimensions](data-model.md#capture) distinguish history from usable delay. Live delay slews, so measure settled echoes and the frozen loop separately. The source can time a first tap from initialization. Preserve its counter and >128-frame sync test, then verify a pair of taps exactly 250 ms apart. The desktop timeout counts all enabled audio as specified, including time spent in another compatible mode. Log that difference from the source looper, which only runs while selected.

**Spectral exception.** `pvoc/phase_vocoder.cc` allocates a 4096-point transform with 1024-frame hops and reserves FFT and analysis/synthesis storage. The remaining space fits three or seven 2032-float planes per channel after the seven-plane cap. `frame_transformation.cc` uses the final plane for phases and increments. Test two stereo or six mono magnitude banks and 32/64 ms refresh hops. Position interpolates banks. Freeze holds their magnitudes while synthesis phase continues.

**Alternatives considered.** Native-rate retuning would require separate musical baselines. An asynchronous DSP worker can miss a hop under load or change offline output. Execute bounded work in the processing path, profiling simultaneous stereo transforms on the smallest block first. Divide transform work within its existing overlap interval if required, preserving output deadlines and order.

## 4. Desktop and host interface

**Decision.** Use C++20, CMake 3.25+ and [Steinberg VST3 SDK 3.8.1 build 84](https://github.com/steinbergmedia/vst3sdk/releases/tag/v3.8.1_build_84) at `3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96` with recursive gitlinks, including VSTGUI `5db272256172557818b6158cf0bb2c4410bddb25`. Use [SDK CMake targets](https://github.com/steinbergmedia/vst3_public_sdk/blob/586dc5e6c8012c3e4b01c79389375cbe96bdb1da/samples/vst/again/CMakeLists.txt) for the bundle, `sdk`, `vstgui_support`, `sdk_hosting` and validator. Disable automatic installation. Lock revisions and include notices with distributions.

**Rationale.** A separate processor and edit controller expose [sample queues](https://github.com/steinbergmedia/vst3_pluginterfaces/blob/4f547e8e102b47de4a8b8aaf343c73b700786372/vst/ivstparameterchanges.h), [gestures](https://github.com/steinbergmedia/vst3_pluginterfaces/blob/4f547e8e102b47de4a8b8aaf343c73b700786372/vst/ivsteditcontroller.h), [latency and tails](https://github.com/steinbergmedia/vst3_pluginterfaces/blob/4f547e8e102b47de4a8b8aaf343c73b700786372/vst/ivstaudioprocessor.h) directly. The controller polls a bounded display snapshot over the [message connection](https://github.com/steinbergmedia/vst3_pluginterfaces/blob/4f547e8e102b47de4a8b8aaf343c73b700786372/vst/ivstmessage.h) on the UI thread. This works without sharing UI pointers with DSP. Test message delivery with the actual host before relying on it for the editor.

**Alternatives considered.** A general multi-format wrapper adds an automation translation layer to qualify for one format. Platform-native editors would duplicate gesture and focus logic. Optional host data exchange alone leaves hosts without that extension uncovered.

## 5. State and automation

**Decision.** Publish coherent, immutable generations to [component state](https://github.com/steinbergmedia/vst3_pluginterfaces/blob/4f547e8e102b47de4a8b8aaf343c73b700786372/vst/ivstcomponent.h). Serialize field by field off audio. Keep one independent point. Recall commits all fields at one boundary and hands each lane back on its first subsequent explicit event. Refresh displays without writing edits. Save held audio or spectral content and musical intervals. Restart playback and timeout on frozen recall.

**Rationale.** The firmware saves raw buffers and heads, omitting controller state, explicit interval and portable validation. Saving mutable memory races active rendering. Continuous lanes may have an implicit previous value, so an unconditional ramp over the first block would undo recall early.

**Alternatives considered.** Replaying parameter gestures risks writing the DAW timeline. Restoring the full engine would revive old grains and external tails. Playback-position snapshots would also make state dependent on the host block size.

## 6. Native qualification and evidence

### Designated Mac host

For FR-015 and T066 the project now designates patched OpenStudio 0.1.09 arm64 Release for all Mac host runs. The system installation omits playback timing and per-track skips from compact telemetry. The designated build supplies those counters after playback and includes the host save, tail and streaming fixes. Windows qualification remains unchanged.

| Input | Pin |
|---|---|
| Source | `ecb2a1f70fb084f43ecb71ff70054ba2e5e0f8a2` plus [host patch](../../tools/host/openstudio-save.patch) |
| Patch SHA-256 | `6521ed667d05b81d4812d7021161617b948fe1252ca2deefa0c65d4461c90db9` |
| Executable SHA-256 | `7ca41ac48052f714eeaa4c2462b36d90ee7f191dec026c8dc5f1143e71957d1d` |
| Bundle digest from `tools/host/openstudio.py` | `d0b7065f9280a0d5bea5661655abe0c25a41ba9403e31cdb6f3ac58c368f4d9b` |

Keep the exact bundle at `.cache/hosts/<executable SHA-256>/OpenStudio.app`. Verify the source bundle before injecting the driver into a disposable copy. A rebuild with a different identity requires fresh review and qualification. The earlier system-host and candidate runs retain their original status.

**Original baseline.** The initial macOS host was the installed OpenStudio 0.1.09 Release. Verified executable SHA-256 `a80e5d31826f77b6a48ab37b39bfe581185355ad7608520346ce4805f39c0ad7`. Its bundled identity reports a dirty source tree, so key evidence to the binary. Probe discovery, parameter queues, message delivery, state round trips, bypass and export with a minimal built effect first. Use disposable projects and a dedicated user profile. Verify any available headless options against actual outputs before adopting them. Drive real editor and lane operations with platform UI automation. Record audio, lane data and watchdog events independently.

**Rationale.** Bundle metadata, bridge action names and scan/export strings indicate possible workflows. They establish no journey results. Host FX suspension may prevent process calls or compensation. Check both the host switch and the exposed bypass parameter. A host limitation leaves that journey open.

**Windows decision.** Defer native Windows build and DAW work to final qualification on Zeus. Use Ableton Live x64 as the alternate qualification DAW. Drive a disposable [Live Set](https://www.ableton.com/en/live-manual/12/managing-files-and-sets/) with Windows UI automation. Verify [VST3 device controls](https://www.ableton.com/en/live-manual/12/working-with-instruments-and-effects/) and record gestures as [Arrangement automation](https://www.ableton.com/en/live-manual/12/automation-and-editing-envelopes/). The Live 12 manual guides the test design. Verify the installed edition, build, audio device, buffers, save and export capabilities on Zeus before running the journey. Reconfirm the historical hardware inventory there.

**Alternatives considered.** A custom host gives deterministic failures and exact callback measurements but cannot demonstrate either DAW's behavior. Manual replays drift. Use the [SDK validator](https://github.com/steinbergmedia/vst3_public_sdk/blob/586dc5e6c8012c3e4b01c79389375cbe96bdb1da/samples/vst-hosting/validator/source/validator.cpp), a module-loading test host and automated DAW journeys together. Reserve human judgment for first use and unresolved musical comparisons.

The design choices are settled. Building, rendering, measuring and host qualification remain implementation work.
