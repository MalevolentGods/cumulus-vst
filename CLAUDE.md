# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Cumulus is a C++20 stereo VST3 effect (Steinberg VST3 SDK 3.8.1 + VSTGUI) built around a portable adaptation of the Mutable Instruments Clouds DSP. `AGENTS.md` holds the same guidelines for other agents; keep the two consistent.

## Commands

Run from the repository root on macOS with Git, Python 3.11+, CMake 3.25+ and the Xcode command-line tools. On Windows use a VS 2022 x64 developer shell and `py -3` in place of `python3`.

```sh
python3 tools/validate.py --profile fast                 # configure, build, run regression checks; run for every change
python3 tools/validate.py --profile fast --case module   # one case from tests/cases.json (filtered runs never qualify a profile)
python3 tools/validate.py --profile full --case G3 --seed 42
ctest --test-dir build -C Release --output-on-failure    # rerun configured tests after a build
ctest --test-dir build -C Release --output-on-failure -R '^state_codec$'   # single CTest case
python3 tools/validate.py --profile host                 # host-facing changes; needs a logged-in desktop with audio output (OpenStudio)
```

- `validate.py` wraps `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release` and `cmake --build build --config Release`, then runs the cases listed per profile in `tests/cases.json` (`fast`, `host`, `full`, `release`; `@fast` includes another profile). Each run writes `artifacts/<timestamp-id>/` with `summary.txt`, `results.json` and an exact `rerun` command per failed case. Exit status is nonzero on any failed or missing required case.
- The built bundle is staged privately at `build/scan/Cumulus.vst3`. Never install it into the user's plug-in folders from automation.
- The first configure needs network access or a cache matching `cmake/inputs.json`. `tools/inputs.py` (run by CMake) fetches the pinned VST3 SDK and Clouds/stmlib reference into `.cache/`. If verification fails, compare the cache to that lock before changing anything.
- CMake options: `CUMULUS_RESTART_STRETCH` (ON; turn off only to reproduce upstream WSOLA silence), `CUMULUS_NATIVE_TRACE` (OFF; native callback observations for the DAW probe).
- `full` and `release` profiles fail while required evidence (DAW journeys, baselines, listening reviews) is missing. Full sweeps are multi-hour; don't start them unless asked. Windows/Zeus (Ableton Live) checks are manual smoke checks done by the owner, described in `specs/001-clouds-vst/quickstart.md`.

## Architecture

The data path runs host → `src/vst3` → `src/engine` → `src/dsp`, with the editor talking to the processor only through lock-free exchange structures.

- `src/vst3/` — `Factory.cpp` registers `Processor` (an `AudioEffect`) and `Controller` (an `EditController`); IDs and the processor's members live in `Plugin.h`. `Processor` owns one `Engine`, the `Session` and the `Exchange`. Its `stateReaders` mutex serializes non-audio state snapshots only; DSP never enters it. `Events.cpp` feeds each callback's parameter queues into the engine scheduler at sample offsets; `Connection.cpp` loads and saves component state streams (via `StateCodec`) and handles controller/processor messages. Some sources are added later in `CMakeLists.txt` via `target_sources(Cumulus ...)`, not in `smtg_add_vst3plugin`.
- `src/engine/` — `Engine` queues input, controls and button presses, renders through `Runtime`, and delays output by a fixed reported latency. `Runtime` (pimpl, `Runtime::Impl` defined in `src/dsp/Clouds.h`) is the per-instance Clouds processor and owns its random state (seeded for reproducibility). `Exchange` is the lock-free hand-off of sessions, capture banks and display data between audio and UI threads (static_asserts on lock-free atomics; commands such as Mark/Recall/Load/quality changes are `Command` values). `Clock`/`Timing`/`Scheduler` convert host time and taps into Clouds' sample-offset press schedule. `Capture` holds frozen audio; `StateCodec` is the versioned component state (contract in `specs/001-clouds-vst/contracts/state.md`).
- `src/dsp/` — one file per mode (`Granular`, `Stretch`, `LoopingDelay`, `Spectral`) plus `Effects.cpp`. `src/dsp/portable/` is the audited Clouds/stmlib subset compiled into the plug-in; keep the upstream MIT notices, and see its README and `tools/reference/audit.md` for the deliberate corrections it carries.
- `src/editor/` — VSTGUI editor: the history surface (`History`), gestures, controls and theme.
- Reference renderer — CMake copies the pinned upstream into `build/audited` via `tools/reference/prepare.py` and builds `clouds_reference` (with ASan/UBSan) and `reference_render`. Musical behavior is compared against this independent build, not against the production code.
- `tools/host/` — `ModuleHost.cpp` is a deterministic SDK module host; most `module_*` CTest cases run it against `build/scan/Cumulus.vst3`. `CallbackGuard` traps allocation, locks and other forbidden calls on the audio thread (`callback_traps` test). The `.js`/`.mm`/`c6*.py` drivers automate OpenStudio for the host profile.
- Tests — `tests/core/*.cpp` are headless C++ executables registered in `CMakeLists.txt` (some take a seed argument, conventionally 42; the full seed set is in `tests/cases.json`). `tests/integration/test_*.py` are `unittest` modules run together as the `tooling` CTest case. `tests/fixtures/` generates sessions and voice material at test time; `tests/compat/v1` holds immutable released sounds.

## Rules that matter here

- Audio thread: bounded work on preallocated memory only. No allocation, deallocation, blocking locks, waits, I/O, logging or lazy initialization anywhere reachable from `process`. A stalled editor must never stall audio.
- TDD is mandated by `.specify/memory/constitution.md`: write the smallest failing test first and confirm it fails for the intended reason. Register new C++ tests in `CMakeLists.txt` with CTest. DSP tests must run without a GUI host; host-facing behavior must also be tested through the built bundle.
- Released parameter IDs, automation mappings and saved state must stay loadable. State changes need recall tests; format changes need migration tests.
- Randomized processing must stay reproducible from a seed. Explain intentional sonic differences (see `tests/differences.md`).
- Style: four-space indent; PascalCase types and file names, lowerCamelCase methods; snake_case for Python.
- Commits follow Conventional Commits (`.cz.toml`, commitizen), e.g. `fix(engine): preserve frozen audio on recall`. `artifacts/`, `build/` and `.cache/` are gitignored and stay out of Git.
- Releases: `.github/workflows/release.yml` builds on `vX.Y.Z-PRE.N` (draft pre-release) or `vX.Y.Z` (final) tags, and the tag version must equal `project(Cumulus VERSION ...)` in `CMakeLists.txt`. Qualification still runs locally, not in CI.

## Spec Kit workflow

Feature work is driven by Spec Kit. The active feature is `specs/001-clouds-vst/` (`spec.md`, `plan.md` with qualification matrix and budgets, `tasks.md`, `data-model.md`, `contracts/` including the acceptance map in `contracts/validation.md`). Task IDs like T066 and case IDs like G1–G4, E1–E5, V1–V4, R1–R7, C5–C7 refer to these documents. The speckit skills are in `.agents/skills/`; helper scripts are in `.specify/scripts/bash/`.
