# Component state v1 to v4

[Instance model](../data-model.md) · [Parameter IDs](host-editor.md) · [Validation](validation.md)

The component owns all project sound data. `getState` writes one self-contained stream. `setState` and controller `setComponentState` use the same validated decoder. The controller mirrors the committed generation and has no separate authoritative sound. No paths, borrowed pointers, native struct layouts, external sample files or host automation curves.

## Wire layout

All integers are unsigned little-endian except PCM16. All floats are IEEE 754 little-endian. Arrays contain no padding. Total stream length is capped at 512 KiB. Each version fixes field order.

| Record | Fields in order |
|---|---|
| Envelope | Four ASCII bytes `CMLS`, u16 version 1 to 4 (writers produce 4), u16 reserved zero, u32 payload bytes, u32 CRC-32/ISO-HDLC of payload, payload |
| Payload | u8 bypass, u8 point present, active Sound, marked Sound only when present |
| Sound | u8 mode, u8 quality, u8 frozen, nine f64 normalized values in ID order 100–108, then from version 2 u8 Sync (0 or 1) and three f64 normalized scatter values in ID order 114–116, then from version 3 two f64 normalized values for Tape (117) and Feedback Boost (118), then from version 4 one f64 normalized Envelope (119), then u32 capture byte count, exactly that many capture bytes |
| Capture prefix | u8 kind (1 audio, 2 spectral), u32 tap interval frames (0 inactive), u16 learned Stretch ticks (0 absent), then kind-specific data |
| Audio | u32 valid frames, channel-major oldest through newest valid frames only, signed PCM16 at standard quality or source µ-law bytes at reduced quality |
| Spectral | u8 valid bank mask, then channel-major arrays. For each channel write bank-major f32 magnitudes followed by u16 initial phases and u16 phase increments. Each bank and each phase vector has 2032 elements. |

## Decode and commit

1. Read exact lengths with checked arithmetic and a hard byte cap. Reject unknown versions, flags, truncation, unexpected bytes, CRC mismatch, invalid booleans, mode or quality outside 0–3 and non-finite or out-of-range controls. A short read never authorizes partially applying a header.
2. A live sound has zero capture bytes. A frozen sound always has a prefix and matching kind, even if empty. Validate lengths against the [quality table](../data-model.md#capture). Audio has no more than ring capacity. Spectral requires exactly the declared quality's banks, only legal mask bits and finite magnitudes in the inclusive range [0, `kMaxSpectralMagnitudeV1`] defined by the [spectral model](../data-model.md#capture). T048a must establish the exact binary32 bound before spectral decoding. Reject larger values, negative values, NaN and either infinity in either sound before synthesis or publication. Require empty banks to be zero. No time-mode fields in Spectral. Validate timing ranges even when the corresponding reader is dormant.
3. Construct both sounds in private slots. Restore audio from index zero, head at valid frames modulo capacity, pad unused space with format silence and rebuild interpolation guards. Restore spectral banks with an empty overlap buffer. Initialize playback and tap timeout per the model. Never restore an in-flight gate, voice, echo or reverb tail.
4. Commit one generation or none. While active use the next safe processing boundary. When stopped ensure read-after-write returns the newly accepted state, even without a new audio call. On rejection return failure, preserve both prior sounds and latch the recovery message. Use the initial sound if no previous state exists. Loading cannot write DAW automation.
5. Encode only a coherent generation. Concurrent saves may observe either side of a change, never a combination. A point recall preserves the point and current bypass. Reopening a project restores the saved bypass too.

## Version 2

Version 2 (tempo sync and per-grain scatter, see `BEADS_UPDATE.md`) adds Sync and the three scatter values to every sound, active and marked, and changes nothing else. Decoders accept versions 1 and 2. A version 1 stream loads with Sync off and scatter centered (0.5), renders exactly as before, and saves back as version 2. `tests/fixtures/sessions.py` writes the expected version 2 bytes for every valid version 1 fixture independently, and `tools/compat.py` replays the version 1 corpus against the same migration. Sync must be 0 or 1 and scatter values finite in [0, 1]; anything else rejects the whole stream.

## Version 3

Version 3 (Tape and Feedback boost) adds two f64 values after the scatter values in every sound and changes nothing else. Decoders accept versions 1 to 3. Older streams load with both at zero, render exactly as before and save back as version 3. Both must be finite in [0, 1]. `tests/fixtures/sessions.py` writes the expected version 3 bytes for every valid version 1 and 2 fixture, and `tools/compat.py` migrates any older corpus the same way. Neither version 2 nor 3 has shipped in a release yet, so neither has a frozen compatibility corpus (T071).

## Version 4

Version 4 (grain Envelope) adds one f64 after Feedback Boost in every sound and changes nothing else. Decoders accept versions 1 to 4. Older streams load with Envelope centered (0.5), render exactly as before and save back as version 4. The value must be finite in [0, 1]. The fixtures and `tools/compat.py` migrate versions 1 to 3 the same way. Cut the release corpus (T071) at version 4.

## Compatibility evidence

Before first release freeze the FUIDs, ID manifest, normalization, valid binary examples and expected renders for all qualities, modes, empty/live states, both point states and active taps. Exercise both architectures as producers and consumers. Retain each release's fixtures under `tests/compat/<version>/`. Every later change reruns all prior loads and automation traces. A format change needs an explicit old-version decoder, migration tests and new golden files. Preserve original bytes and expected audio. Version 1 begins with no prior releases.

### Version 1 spectral domain

The approved `kMaxSpectralMagnitudeV1` is **536870912** (2²⁹, IEEE binary32 `0x4e000000`, bytes `00 00 00 4e` little-endian), inclusive on all targets. Test every magnitude in both sounds, including unselected banks. Reject negative, non-finite or larger values before committing either sound. See the [derivation and extreme fixtures](../data-model.md#spectral-magnitude-limit-for-v1) for the 4096-point transform, accumulation bound and safe synthesis conversions. Changing this limit requires compatibility review.
