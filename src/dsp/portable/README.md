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
