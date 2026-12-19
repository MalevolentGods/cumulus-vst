# Validate Cumulus

The Mac fast and host profiles build a private Release bundle at `build/scan/Cumulus.vst3`. Keep this directory separate from your installed plug-ins. The full and release profiles fail while any required evidence is missing.

## Check the inputs

From the repository root on the Mac, use Git, Python 3.11+, CMake 3.25+ and the Xcode command-line tools. The example uses the supplied checkout relative to this repository.

```sh
.specify/scripts/bash/check-prerequisites.sh --json --require-spec
git -C ../../public/eurorack rev-parse HEAD
git -C ../../public/eurorack ls-tree HEAD stmlib
clang++ --version
cmake --version
python3 --version
```

Expect `specs/001-clouds-vst` and its design documents. Compare the two Git hashes to [research](research.md). The empty submodule directory is expected. The runner fetches the exact companion into its own cache. No change to the supplied tree is needed.

## Prepare and test a build

Use the [designated machines and audio settings](plan.md#qualification-matrix-and-budgets). Supply Git and first-run network access or a verified cache of the pinned dependencies. Native host runs need a logged-in test desktop, an available audio device and OS permissions for the test driver. Use the patched OpenStudio bundle in the project host cache. For Windows qualification use a native x64 Visual Studio 2022 developer shell, the Windows 11 SDK and Ableton Live x64 on Zeus. Record the Live edition and build. Confirm the test account can save Live Sets and export audio. Use `py -3` in place of `python3` there.

```sh
python3 tools/validate.py --profile fast
python3 tools/validate.py --profile host
python3 tools/validate.py --profile full
```

The Mac host profile needs a logged-in desktop and an available output. It uses the [designated OpenStudio Release](research.md#designated-mac-host) for the scan and a private copy with isolated preferences for project automation. Close any unsaved test projects first. A changed OpenStudio build or asset name needs a driver review. Check the host hash, device restoration and the exact automation points in the retained run. The reference is pinned in `cmake/inputs.json`. If verification fails, compare the checkout and cache to that lock before changing anything.

On the Mac, restore the exact pinned bundle from the retained Release build if the project host cache is missing. Run these commands from the project root. The copy step refuses to overwrite an existing bundle.

```sh
python3 -c 'from tools.host.openstudio import DAW, ROOT, BUNDLE_HASH, bundle_digest, verify_host; import shutil; source=ROOT/"build/openstudio-release/OpenStudio_artefacts/Release/OpenStudio.app"; assert bundle_digest(source)==BUNDLE_HASH; shutil.copytree(source,DAW.parents[2]); verify_host()'
```

For a populated cache, verify the host and run the two profiles separately. The speaker helper is built as described in the [stress notes](../../tools/host/schedule.md#t066-callback-arrivals-and-infinite-tails). Choose a fresh stress directory.

```sh
python3 -c 'from tools.host.openstudio import verify_host; verify_host()'
CUMULUS_STUDIO_SPEAKERS=1 /usr/bin/caffeinate -di python3 tools/validate.py --profile host
d=artifacts/mac/t066/c6/designated-30
/usr/bin/caffeinate -di python3 tools/host/c6_native.py "$d" 1800 --studio-speakers
python3 tools/host/check_save_run.py "$d"
```

For T066 use the [Mac module matrix commands](../../tools/host/schedule.md#t066-mac-module-matrix-december-18) to run the paced and offline cells, replay raw timings and retry failures separately. The default serial sweep requires over 19 hours. Keep the 30-minute harness and native host runs separate.

For a shorter diagnosis, use `python3 tools/validate.py --profile fast --case module` or `python3 tools/validate.py --profile full --case compatibility`. A filtered result never qualifies the profile. Use `ctest --test-dir build -C Release --output-on-failure` to run the configured local tests after building. The v1 compatibility archive remains provisional until both targets load it and the owner reviews it.

Inspect `probe/summary.txt`, `integration/driver.log` and `integration/integration.json` inside the host run. The project folder includes the native lane data, diagnostic playback, two saved sounds, two marked sounds and `candidate.wav`. The 44.1 kHz/256 integration run covers one cycle. Qualification at 48 kHz/128 with ten cycles and the 96 kHz stress run remain separate. Keep failed run folders. Allow space for the private DAW copies and audio.

Each command independently prepares inputs, builds and runs the [selected checks](contracts/validation.md). Run `fast` on every change, `host` for the early integration probe and host-facing changes, and `full` on schedule and for candidates. On Windows, expect a disposable Ableton Live Set, recorded Arrangement automation, a reopened Set and a rendered WAV for comparison. The runner stages the candidate into an isolated scan location, creates disposable projects, performs UI actions, records rendered audio and restores test settings. It must verify the loaded binary and leave personal projects and plug-ins untouched.

## Windows smoke check (Zeus)

Run `py -3 tools\validate.py --profile fast` in a VS 2022 x64 developer shell. Then copy `build\scan\Cumulus.vst3` into your VST3 folder, rescan in Live and check by hand:

1. Insert Cumulus on two audio tracks playing a loop. The editor opens, the history moves and both tracks sound independent.
2. Turn the dials, freeze, mark and recall. Double-click Pitch to return to unison.
3. With Automation Arm and Arrangement Record on, record a dial move. Close the editor and play it back. The move replays.
4. Toggle the plug-in's Bypass, then Live's Device Activator. Audio passes dry with Bypass and resumes cleanly with both.
5. Save the Set, reopen it and confirm settings and the frozen sound return. Export the range to WAV with normalization off.

Note the Live build and anything odd in `artifacts/zeus/`.

## Check the results

| Journey | Expected result |
|---|---|
| Fresh insert → freeze → move → release | G1–G4 find both layers, identify only the held word while wet and frozen, verify pitch and density, then recover live input. |
| Drag → mark → vary → recall | E1–E3, E4a, E4b and E5 verify both axes, visible activity and the stored source. Position and Pitch rejoin automation separately without lane changes. |
| Switch voices → tap → freeze → bypass → restore | V1–V4 and R1–R7 preserve compatible material, show destructive changes, exclude the bypassed hit and verify the [quality-specific expiry](data-model.md#capture). |
| Record → close editor → save two instances → reopen → export | D1–D3 and C5 recover both points and sounds, compare replay and offline export and count ten consecutive native cycles per platform. |
| Stress and safety | C6 and C7 require clean diagnostics and measured callback, memory and latency limits. Check the native DAW report separately from module results. |

Read `artifacts/<run>/summary.txt` and `results.json`. Any failure or missing required check returns nonzero. For diagnosis use the exact rerun command from the result, for example `python3 tools/validate.py --profile full --case G3 --seed 42`. Keep original failures, logs, traces and audio until the cause is resolved.

## Qualify a release

Collect both native full reports and build outputs in the candidate evidence directory under `artifacts/`, keyed by the same source revision. The runner collects the cross-platform compatibility results, reviewed baseline identities, [first-use results and any required listening reviews](contracts/validation.md#cross-cutting-decisions). These human observations cannot be replaced by a smoke test. Run the aggregate check on the Mac.

```sh
python3 tools/validate.py --profile release
```

Expect matching candidate hashes per target, complete support coverage, passing acceptance cases and no outstanding review or unresolved intermittent failure. A missing DAW journey, baseline, study or required comparison must fail the release check.
