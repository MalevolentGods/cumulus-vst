# Portable Clouds subset

The source under this directory originates in the Clouds and stmlib revisions in
`cmake/inputs.json`. The original MIT notices accompany each file. The production
target compiles these files independently of the sanitizer reference renderer.
Reference preparation never rewrites these files.

The subset carries the audited release crossfade, table endpoint and zero-overlap
corrections described in `tools/reference/audit.md`. The player owns its random
state and consumes explicit press counts at each of 32 sample offsets. The
original probability and pan draws retain their order for a single press.
Saturation records excess presses without stealing a voice or deferring one.
The bit reinterpretations use C++20 `std::bit_cast`.

Cumulus additions after Mutable Instruments Beads (`BEADS_UPDATE.md`) extend
`Parameters::Granular` with `clocked` and three scatter amounts. `clocked`
turns off automatic onsets so a tempo grid can supply every start as presses.
Each nonzero scatter amount draws one extra value per grain, after the pan
draw. `envelope_skew` (Beads' percussive and reverse grain shapes) moves the
peak of each grain's envelope triangle via an optional `Grain::Start`
argument. With all of these at zero (the default) the player draws,
schedules and renders exactly as before.
