# Repository Guidelines

## Project Structure

Cumulus is a C++20 VST3 audio effect based on Mutable Instruments Clouds.

- `src/dsp/` implements the processing modes. Preserve upstream notices in `src/dsp/portable/`.
- `src/engine/` manages timing, capture, scheduling, and saved state.
- `src/vst3/` connects the processor and controller to the host. `src/editor/` contains the controls and display.
- `tests/core/` covers DSP and engine behavior. `tests/integration/` covers the built plug-in and validation tools. Audio samples, generators, and provenance live in `tests/fixtures/`.
- `specs/001-clouds-vst/` contains the [quickstart](specs/001-clouds-vst/quickstart.md), design, and acceptance contracts.

## Build and Test Commands

Run routine checks on macOS from the repository root with Git, Python 3.11+, CMake 3.25+, and Xcode command-line tools. The first build needs network access or cached dependencies matching `cmake/inputs.json`.

- `python3 tools/validate.py --profile fast` builds the private Release bundle at `build/scan/Cumulus.vst3` and runs regression checks. Run it for every change.
- `ctest --test-dir build -C Release --output-on-failure` reruns configured tests after building.
- `python3 tools/validate.py --profile host` exercises host-facing changes in the pinned OpenStudio build. Use a logged-in desktop with audio output. Reserve Zeus for Windows validation in Ableton Live.

## Coding Style and Audio Safety

Use four-space indentation. Follow existing C++ naming with PascalCase types and files, and lowerCamelCase methods. Use snake_case for Python functions and modules.

Keep audio callback work bounded and preallocate memory. Avoid allocation, deallocation, blocking locks, waits, I/O, logging, and lazy initialization anywhere on the audio thread.

## Testing Guidelines

Confirm a regression test fails before changing behavior. Register C++ tests such as `tests/core/Timing.cpp` with CTest. Name Python `unittest` modules `tests/integration/test_*.py`. Test DSP headlessly with reproducible seeds and host behavior through the built plug-in. Cover state changes with recall tests and format changes with migration tests.

## Commits and Pull Requests

History contains only `Initial Commit`. Follow the Conventional Commits configuration in `.cz.toml`, for example `fix(engine): preserve frozen audio on recall`.

Describe the behavior change, link the relevant task, and attach validation results from `artifacts/<run>/`. Explain intentional sonic differences. Preserve failure logs and audio locally. Keep generated bundles and reports out of Git.
