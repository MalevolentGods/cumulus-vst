# Beads update

Mutable Instruments Beads (2021) is the follow-up to Clouds. It keeps the same
idea, a granular processor over a short recording of the input, and adds the
features listed below. This document describes the five Beads features chosen
for Cumulus, how each would fit the plug-in, and the order of work.

The Beads source is MIT-licensed, like Clouds. Code adapted from it keeps the
upstream notice and is recorded in `THIRD_PARTY_NOTICES.md` and in
`tools/reference/audit.md`, the same way as the portable Clouds subset.

## Ground rules

- **Off by default and identical when off.** Every new control defaults to a
  setting that leaves the sound exactly as it is today. With the new controls
  at their defaults, renders still match the independent Clouds reference.
- **Old projects and presets keep loading.** New controls are new parameter
  IDs. Released IDs, their ranges and component state version 1 keep loading;
  version 1 projects open with the new controls at their defaults.
- **Reproducible.** All new randomness draws from the instance's seeded random
  state, so a render with the same seed gives the same output.
- **Audio thread rules still apply.** No allocation, locks or I/O in
  `process`. All new state is preallocated.

## 1. Tempo sync

**In Beads.** A clock on the Seed input sets the grain rate. Density then picks
a multiple or division of that clock instead of a free rate. In delay mode the
delay times lock to the clock, and taps on the Seed button set the tempo.

**In Cumulus.** A new **Sync** switch locks timing to the host tempo and
transport.

| Mode | Sync off (today) | Sync on |
|---|---|---|
| Granular | Density left of center gives regular grains at a free rate, right of center random grains | Left of center fires grains on beat divisions, from 1/1 near the center to 1/32 at the far left (1/1, 1/2, 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32). Right of center fires on a 1/16 grid, each step with a chance that rises from none at the center to every step at the far right. The center still means "Trigger only". |
| Looping Delay | Position sets a free delay time, Size a free loop length | Position picks a delay time and Size a loop length in note values (1/32 through 1/1, including triplets). Values longer than the buffer are left out. Pitch keeps working. |
| Stretch, Spectral | Unchanged | Unchanged. Sync is shown as having no effect. |

- When the host transport plays, the grid follows the host's musical position,
  so grains land on the beat and stay locked through loops and seeks. When the
  transport is stopped, the grid keeps running at the host tempo (120 BPM if the
  host gives none), so Sync is still audible while you tweak.
- Grid grains use the same voices as Trigger. A manual Trigger still adds a grain
  on top of the grid.
- Tap tempo on Trigger (Beads' Seed button) is left for later. In a DAW the host
  tempo is nearly always the better source.

## 2. Per-grain randomness

**In Beads.** Time, Size, Shape and Pitch each have an amount control. Turned
right, every new grain draws its own random value around the knob setting.
Turned left, the value wanders slowly and smoothly instead.

**In Cumulus.** Three new bipolar controls, centered by default: **Position
scatter**, **Size scatter** and **Pitch scatter**.

- **Right of center (scatter).** Each new grain gets its own value. Position and
  Size blend from the knob toward a uniformly random value as the amount rises;
  at full scatter grains come from anywhere in the buffer. Pitch spreads up to
  ±12 semitones. Scatter applies to Granular, the only mode with grains.
- **Left of center (drift).** The control wanders slowly (about one change every
  three seconds) around the knob setting, as if someone were turning it. Depth
  grows toward the left. Drift works in every mode.
- At the center (the default) nothing changes and no random numbers are drawn,
  so the seeded sequence and the output match today's exactly.

## 3. Tape character

**In Beads.** The "media" quality settings colour the sound: two tape settings
add wow (a slow pitch wobble), flutter (a faster one), a lowpass filter and soft
saturation in the feedback loop; the vintage digital setting runs at 12 bits
and 32 kHz.

**In Cumulus.** A separate **Tape** control, from clean at zero to a worn
cassette at full. It adds wow and flutter on the wet signal through a short
modulated delay line, a gentle lowpass and soft saturation in the feedback
loop. It is a new control rather than another Quality setting, because changing
Quality clears the held audio and Tape should be safe to automate.

## 4. Safer feedback

**In Beads.** The feedback path has an input limiter and soft clipping, and
there is another limiter in front of the reverb. Feedback can be pushed to
three times unity, into self-oscillation, without running away.

**In Cumulus.** Add a limiter and soft clipper inside the feedback loop and a
limiter ahead of the reverb, and a **Feedback boost** control that raises the
loop gain up to three times into controlled self-oscillation. Feedback itself
keeps its released range and mapping, so old projects and automation play the
same; at zero boost the new stages are skipped entirely.

## 5. Reverse and percussive grains

**In Beads.** The grain envelope sweeps continuously from square, through a
fast decay and a bell, to a reverse envelope that swells and cuts off.

**In Cumulus.** Clouds' Texture already moves from square to bell (with the
diffuser above three quarters). Add an **Envelope** control that keeps Texture
as it is and adds the decay and reverse shapes: left of center percussive
(sharp attack, falling tail), center the current Texture shape, right of
center reverse. Granular only.

## Order of work

1. Tempo sync. Parameter 113 (Sync).
2. Per-grain randomness. Parameters 114–116 (Position, Size and Pitch scatter).
3. Tape character.
4. Safer feedback.
5. Reverse and percussive grains.

Items 1 and 2 are built (December 19). Together they add four parameters and
component state version 2. Items 3 and 4 followed the same day (parameters
117 and 118, state version 3), then item 5 (parameter 119, state version 4).
All five are built.

## What changes for 1 and 2

- **Parameters.** 113 Sync (on/off), 114 Position scatter, 115 Size scatter,
  116 Pitch scatter (−100 % drift to +100 % scatter, 0 % default). All are
  automatable. The scheduler grows from 13 to 17 lanes.
- **State.** Version 2 adds Sync and the three scatter values to each sound
  (current and marked). Version 1 streams still load, with Sync off and
  scatter at the center. Factory presets set Sync off and scatter centered;
  user preset files gain optional `sync` and `scatter` lines that older files
  simply lack.
- **Editor.** A new Motion row under the existing panels holds the Sync switch
  and the three scatter dials, dimmed in modes where they have no effect.
- **Tests.** Beat-grid timing against the host transport (playing, stopped,
  loops, tempo changes); grain onsets landing on the grid; per-grain scatter
  and drift ranges; identical output and random sequence at the defaults;
  state version 1 to 2 migration; scheduler and module-host checks for the new
  IDs; and the editor test for the new row.

## Status of 1 and 2 (December 19)

Built as described above, with these specifics:

- **Granular sync.** Density left of center picks a beat division (4 beats
  down to 1/8 beat, slower toward the center); the center leaves only
  Trigger; right of center plays a 1/16 grid with a rising chance of a grain
  on each step. While Sync is on, Clouds' own grain timer is held so only grid
  steps and Trigger start grains. The grid follows host beats while the
  transport plays and free-runs at the host tempo (120 BPM fallback) when it
  is stopped.
- **Looping Delay sync.** Position and Size pick note values from 1/32 to a
  whole note that fit the recording, unless a tap tempo is active.
- **Scatter.** Right of center each new grain draws its own position, size
  and pitch (up to ±12 semitones). Left of center the value drifts slowly
  (new target about every three seconds) in every mode. At the center no extra
  random numbers are drawn, so existing sessions render byte-for-byte the same
  (checked by replaying the 104 version 1 compatibility renders).
- **Editor.** A Motion panel below Atmosphere and Memory with the Sync switch
  and three bipolar dials; the window is now 900 × 968. Readouts say what the
  controls are doing ("Grains every 1/4", "1/16 grid · 40 % chance", "Drift
  35 %", "Scatter 60 %", "inactive" outside Granular).
- **Presets.** Three new factory presets: Tempo Stutter, Scattered Light and
  Wandering Echo (13 in total).
- **Tests.** New `motion` (core) and `module_motion` (built bundle) cases;
  scheduler, state, preset-file, module-contract and editor tests extended;
  OpenStudio host checks updated for 17 parameters and the 122-byte state.

## Status of 3 and 4 (December 19)

- **Tape (117).** 0–100 %, zero is clean and bit-identical. On the wet signal
  of every mode: wow (about half a hertz, up to 2.5 ms deep, its depth slowly
  wandering from a seeded random source) and flutter (7 Hz, 0.12 ms) through a
  short modulated delay that is zero at zero Tape, so turning it up never
  jumps, then a lowpass from 12 kHz down to 4 kHz. In the feedback loop it
  blends in soft saturation. At full a 1 kHz tone wanders by about 20 cents.
- **Feedback boost (118).** 0–100 %, zero is off and bit-identical. Raises the
  loop gain up to three times. A peak limiter (instant attack, smooth release)
  and a hard-bounded soft clip hold the loop, and a second limiter keeps the
  signal into the reverb under full scale. Measured in Stretch with the input
  stopped: plain Feedback 0.6 dies away, with full boost it rings on; at
  Feedback 1 Clouds' own loop overshoots full scale (peak 1.12), with boost it
  stays at 0.95.
- **Why a separate boost control.** Extending Feedback's own range would
  change the sound of released projects and automation at the top of the dial,
  which the project rules forbid.
- **Editor.** Boost and Tape sit in the Atmosphere panel beside Feedback and
  Reverb (six smaller dials; "Stereo spread" is labelled "Spread").
- **Presets.** Worn Cassette (Looping Delay, Tape 75 %) and Endless Bloom
  (Stretch, Feedback 85 % with 70 % boost), 15 in total.
- **Tests.** New `character` (core) and `module_character` (built bundle)
  cases; scheduler, state (version 3 fixtures and migrations), preset-file,
  module-contract and editor tests extended; OpenStudio host checks updated
  for 19 parameters and the 138-byte state.

## Status of 5 (December 19)

- **Envelope (119).** −100 % to +100 %, centered by default. The grain's
  triangle peak moves from the middle (center, exactly Clouds' shape, so
  Texture works as before) toward the very start (left: sharp attack, falling
  tail) or the very end (right: the grain swells and cuts off, like reversed
  sound). Texture still shapes the result: below half it flattens the top,
  above half it blends toward the smooth window. Granular only; the readout
  says "inactive" elsewhere.
- **Implementation.** `clouds::Grain::Start` takes an optional skew, set from
  `Parameters::Granular::envelope_skew`. At zero the peak, rise and fall
  factors are exactly 1, so the envelope arithmetic is bit-identical to
  upstream (checked sample by sample, and by the version 1 replays).
- **Editor.** Envelope is the sixth dial in the Grain panel, after Texture.
- **Presets.** Plucked Grains (percussive) and Reverse Swells (reverse, an
  octave down with a little Tape), 17 in total.
- **State.** Version 4 adds one f64 per sound; the default session is 146
  bytes. Versions 1 to 3 load with Envelope centered.
- **Tests.** Envelope cases in `character` and `module_character`; scheduler,
  state (version 4 fixtures and migrations from 1, 2 and 3), preset-file,
  module-contract and editor tests extended; OpenStudio host checks updated
  for 20 parameters and the 146-byte state.
