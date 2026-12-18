# Independent Clouds renderer audit

The locked input trees remain untouched. CMake regenerates a private copy under
`build/audited` using exact substitutions in `prepare.py`. No product code is
linked. On Mac the library and both executables use ASan, UBSan, float divide
and float cast diagnostics with recovery disabled.

Each invocation accepts a path stem, unsigned seed, mode and quality. Each
128-byte little-endian stereo PCM16 block in `.pcm` has one `.params` row
of nine contract values in ID order (Pitch in semitones), Freeze, Trigger and
gate. The zeroed process owns both firmware-sized arenas. Prepare once before
audio, then process 32 frames and prepare once per millisecond. Retain untrimmed
`.out` and one `.trace` row per quantum with zero-based quantum, RNG state,
candidate cursor and cumulative completed searches. Each search batch advances
floor(N/4)+16 candidates, so four batches suffice. Abort on incomplete consumption.

## Safety review on the Mac

| Reproducer | Observation in the locked implementation | Private change |
|---|---|---|
| release, short | ASan read outside the 256-sample stack tail, with unwritten samples on short holds | Count forward from the first captured frame, restart on a new hold and keep the original gain countdown |
| shift, stretch | UBSan shift by 32 at bit zero | Use only the current word at zero. Complete the search before consumption and isolate the 4096-word pitch delay from the search workspace |
| phase | FFT uses unsigned negative indexing and phase conversion can exceed 16 bits | Negate a signed FFT index and truncate the bounded phase increment through signed 32 bits before unsigned wrap |
| tables, pitch | ASan reads past the last grain-size or envelope value | Return the exact knot without fetching a neighbor |
| overlap | Zero grain count divides by zero | Disable automatic deterministic starts at zero while retaining trigger and random draws |

The original failures are in `artifacts/red`. All eight reproducers and the
three-seed repeatability check passed under diagnostics. The normal granular
control gave byte-identical pristine and patched PCM at Clang -O1 under the
same sanitizers, 1800 quanta per seed. Local comparisons are in
`artifacts/safety/{orig,check}-SEED.pcm`.

| Seed | SHA-256 for both outputs |
|---|---|
| 1 | afc0e20ef6d15a8d2a924487dc05a30763c630547a8426a70225d1b02428bf33 |
| 42 | 696adfd4495c09ad348cfa5294a8421894e9be312650fb5c0d77b088bed4fb45 |
| 3735928559 | db268b017545175948916133a197f0861b8dacf396b09d8a275c7f551503582b |

## Stretch reference approved by the project owner on 2026-12-16

Window::Init sets done to true. Start leaves that flag untouched and OverlapAdd
returns immediately. A mixed render passes through dry sound and hides this
defect. With H stereo, seed 42, full wet and quality 0, every sample from
seconds 1 through 8 is zero in `artifacts/red/reference/1-0.out`.
This is a defined behavior change, separate from memory safety.

The default CMake option CUMULUS_RESTART_STRETCH resets done and half on
Start. The same interval peaks at 1424 PCM counts with 825 completed searches
over eight seconds. The proposal passed all 48 fully wet smoke renders under
diagnostics in `artifacts/20261216-205108-1dcb5a38`. These are diagnostic
outputs. The reference correction is approved. Product listening acceptance remains open.
163c1590381f76951ae1704437c64dc23a4b6c702172b584cf4d921b6fcdc1fd  artifacts/safety/hits.wav
1b063fccc92f4d79e3c813c2ddfcf1de078eae2502d8b0da591772d3b9be1abe  artifacts/safety/restart.wav
7210a2c1b6fcffe63bf1e266cac3fd9276babbc5c6d548ae212c860bdb654f10  artifacts/safety/unchanged.wav

### G4 blend ramp

The 2,000-quantum ramp from zero to one in tests/fixtures/granular.py triggered
an ASan read immediately past the 17-element lut_xfade_in. Reproduce using
seed 42, mode and quality zero. See artifacts/red/us1/xfade.log. A floating
interpolator can exceed the endpoint even for normalized input. Clamp only
the value sent to the two lookup tables to [0,1]. The interpolation state and
all in-range values remain unchanged. Keep the original checkout untouched.
