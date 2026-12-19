# Clouds comparison register

Every open row requires unchanged input hashes, the measured delta, original
audio and a named reviewer before acceptance. Repeat X with two independent
listeners for flagged transitions. Ask “Does the change preserve the attack,
motion and release without a new click or level jump?”

| Source | Change and musical purpose | Case | Delta and evidence | Reviewer and decision |
|---|---|---|---|---|
| Window starts remain done | Restart Stretch windows so the phrase plays | H, V1 | Wet peak 0 to 1424 PCM counts, [audit](../tools/reference/audit.md) | Project owner approved reference correction. Product listening open |
| Tail reads past recorded extent | Start at captured frame zero for safe release | short, release, G2 | ASan failure cleared, audit | Open |
| Word shift, FFT index and phase casts | Defined wrap for repeatable timing and pitch | shift, phase, V3 | Sanitizers clean, audit | Open |
| Endpoint interpolation and zero overlap | Preserve exact knots and manual-only center | pitch, tables, overlap, G3 | Normal control bit identical for three seeds, audit | Open |
| Shared delay and search workspace, incomplete correlation | Separate pitch memory and finish searches for stable sweeps | stretch, V1 | 825 completed searches in eight seconds, audit | Open |
| Firmware soft-converted dry | Transparent aligned host dry for parallel mixing | G1, R5 | Pending | Open |
| Hardware bypass | Pause wet clock and exclude bypass input to protect holds | R5 | Pending | Open |
| Fixed 32 kHz | Convert host audio and compensate adapter delay | D3 | Pending | Open |
| One trigger bit per quantum | Ordered starts up to voice count to preserve rapid gestures | G3 | Pending | Open |
| Timing advances only in selected looper | Count all enabled time for predictable tap expiry | V2, C5 | Pending | Open |
| Raw buffer persistence | Restore held captures with fresh readers, tails and tap timeout | C5, E3 | Pending | Open |
| Beads additions, off by default | Sync and Position, Size and Pitch scatter (`BEADS_UPDATE.md`) add tempo-locked onsets and per-grain randomness that Clouds lacks | `motion`, `module_motion` | None at defaults: all version 1 compatibility renders are byte-identical (`tools/compat.py`); new behavior only when a control moves | Open: listening review |
| Tape and Feedback boost, off by default | Tape adds wow, flutter, a lowpass and loop saturation; Feedback boost drives the loop up to three times under a limiter and soft clip, with a limiter before the reverb (`BEADS_UPDATE.md`) | `character`, `module_character` | None at zero: version 1 compatibility renders stay byte-identical; both stages are skipped outright | Open: listening review |
| Grain Envelope, centered by default | Envelope moves each grain's envelope peak toward the start (percussive) or end (reverse), after Beads (`BEADS_UPDATE.md`) | `character`, `module_character` | None at center: the envelope arithmetic is exact and version 1 compatibility renders stay byte-identical | Open: listening review |

## Mac voice comparison, 2026-12-16

`tests/fixtures/voices.py` renders 8 seconds per mode and quality. The 48
independent process comparisons under `artifacts/voices` used seeds 1, 42
and 3735928559. All 12,288,000 stereo PCM16 frames matched sample for sample.
The maximum sample, first-difference and adjacent 10 ms RMS deltas are
therefore zero, including the trigger, pitch, Freeze and release changes in
these fixtures. The raw comparison covers the 32 kHz engine. Host conversion,
musical acceptance, long tails and two-listener review remain separate.

The reference clock pauses outside Looping Delay. Cumulus counts enabled
frames during a compatible excursion, including a 100 ms Stretch interval
in the test. An 8 s bypass adds zero elapsed frames. After a held recall,
the 250 ms interval starts a fresh timeout. For the four qualities the
first expired 1 ms ticks are 1020, 1854, 4084 and 7420, all within 0.5 ms
of the model. This deliberate difference prevents an old tap from returning
after leaving the mode. See `tests/core/Timing.cpp`. Listening review is open.

The first mode journey under `artifacts/history-0i_00ej3` exhausted the
8 s clip. OpenStudio delivered only zero-frame flushes after playback ended.
The pending quality command waited for a processing boundary, then a save
observed controller and processor disagreement. Keep the failed run for
stopped-host review. The active journey now explicitly starts the clip at
each mode. An active playback result cannot qualify stopped-state saves.

The repeat under `artifacts/history-nlqxdl01` used a fresh playback start and
prefilled each time-domain quality before selecting a hit. All 16 cases
returned held audio and matching component and controller values, including
after editor recreation. The original marked sound survived every transition.
The diagnostic observations include the selected memory size and the tap and
sweep durations actually delivered by the UI. UI timer jitter varies these
intervals. The exact 250 ms and 500 ms checks use the clocked fixtures.
