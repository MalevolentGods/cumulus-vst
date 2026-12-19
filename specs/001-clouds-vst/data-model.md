# Cumulus instance model

[Plan](plan.md) · [Host and editor](contracts/host-editor.md) · [State format](contracts/state.md)

Each processor owns one session. Only immutable coefficient tables and resource data may be shared. Frame counts use the clock specified below. Any conversion between clocks carries its fractional remainder.

## Session and sound

| Entity | Fields | Invariants |
|---|---|---|
| Session | active Sound, optional Return point, bypass, generation, recovery reason | One active sound. A point never refers to another point. Bypass belongs to the instance, outside musical recall. Generation increases on each committed change. |
| Sound | mode, quality, nine normalized values, Freeze, optional held Capture | Modes and qualities use the order in the [parameter contract](contracts/host-editor.md). All values finite in [0,1]. Frozen always has a capture, including an explicitly empty one. Live sound persists settings only. |
| Return point | marked Sound, optional frozen content by immutable reference in memory | Empty at creation. Mark replaces it atomically. Repeated recall, quality changes and reset leave it intact. |
| Runtime | active capture storage, RNG, current gate, voices, phase, sweep, delay, filter and effect memory, resampling state, clock | Separate per instance. Only held content and the timing metadata below cross a restore. Reset initializes all runtime fields. |
| Performance | DAW-owned ordered parameter points with sample offsets, per-ID previous values and pending handoff bits | Never embed the DAW timeline in a sound. Trigger is a momentary input. Its held value and pending starts are transient. |
| Display | generation, input/output peaks, envelope bins, valid range, actual selection, voice markers, tap state, mode, quality, values, Freeze, point status, notices | Derived from processing. Bound to 512 history columns and 64 voice records. The editor can request a fresh snapshot without restarting DSP. |

## Capture

A capture has a kind, quality and valid extent. Storage dimensions are derived from quality, independent of host rate, stereo bus and block partition. Source derivation and rounding are in [research](research.md).

| Quality ID | Internal audio | Channels | Ring frames per channel | Max grains | Usable tap frames | Tap expiry in seconds | Spectral banks per channel |
|---|---|---:|---:|---:|---:|---:|---:|
| 0 standard stereo | 32 kHz PCM16 | 2 | 32696 | 32 | 32632 | 1.01975 | 2 |
| 1 standard mono | 32 kHz PCM16 | 1 | 59384 | 40 | 59320 | 1.85375 | 6 |
| 2 reduced stereo | 16 kHz µ-law | 2 | 65400 | 46 | 65336 | 4.08350 | 2 |
| 3 reduced mono | 16 kHz µ-law | 1 | 118776 | 57 | 118712 | 7.41950 | 6 |

- **Audio** owns a common next-write head and valid frame count in [0, ring frames], shared across channels. Wrap the head modulo capacity. Unwritten regions read as silence. Rebuild eight interpolation guard samples from the head of physical storage. The three time-domain modes share this ring. Mono capture folds the inputs to their mean and still feeds stereo processing.
- **Spectral** holds the indicated banks of 2032 magnitudes per channel, a validity mask, and 2032 phase increments per channel. Each hop spans 1024 internal frames. Store a canonical starting phase on freeze for deterministic resynthesis. Synthesis phase then advances independently. Position addresses banks, with no implied number of seconds of prior waveform. Each stored magnitude must be finite and in [0, `kMaxSpectralMagnitudeV1`]. In T048a derive the bound from the audited input representation, maximum analysis-window gain, transform normalization and safe numerical range of the reference analysis and production synthesis paths. Before implementing spectral decoding, record the derivation, approved value, exact binary32 representation and supporting fixtures here and the identical bound in the [state contract](contracts/state.md). Use one bound on both platforms. Changing an adopted bound requires compatibility review.
- **Timing** stores an active Looping Delay interval in internal frames (129 through usable tap frames) or none. Store a learned Stretch sweep duration in 1 ms ticks (10 through 10000) when available. Retain learned timing for its owning mode while compatible, discard on a destructive transition. Keep elapsed counters, sweep cursor and loop playhead transient. Expire sync in enabled processing time even while another compatible mode is selected, so leaving Looping Delay cannot extend a tap indefinitely. Advance the tap counter with non-bypassed audio including Freeze. On timeout drop sync and its indicator together and return to free control. A restored active interval starts with zero elapsed time. Freeze alone never restarts the counter.

## Transitions

| Event | Atomic result |
|---|---|
| Insert | Start with the contract defaults, empty live capture, point empty and gate up. |
| Freeze on / off | Pin the current valid history or explicit silence. Continue processing playback. On release resume capture with the bounded source crossfade. Never admit new input into held material. |
| Granular ↔ Stretch ↔ Looping Delay | Preserve history, quality and Freeze. Reset incompatible readers and apply the source filter and pitch transition rules. Tap status is only shown in Looping Delay. |
| Enter or leave Spectral, or select a different quality | Invalidate active history and timing, clear incompatible processing, release Freeze and show the reason. Canceling a manual change preserves all state. An automated mode change never waits for the editor. |
| Mark / recall | Mark the current generation. Reject empty recall. Frozen recall installs held content and timing, restarts at the initial reader position and clears voices, overlap, old dry/wet pipeline data for future samples, feedback and reverb. Live recall installs settings and resumes recording without importing old audio. Preserve compatible current live history, otherwise start empty. Release Trigger. Apply the per-control handoff. |
| Reset | Restore starting sound, clear active history, pending events from the old sound and all effect memory. Keep the point and host bypass. Silence after the compensated boundary must be clean. |
| Bypass / resume | Keep the original audio delay running. Suspend wet input, capture, conversion phase, tap time, readers, RNG, filters and tails. Resume them from exactly that state. Continue accepting control edits. Dry/Wet zero advances the whole engine. |
| Stop, seek, block/rate change or editor recreation | Preserve held content, timing and point. Rebuild rate-dependent conversion and compensation outside processing when needed. Rebase host offsets and discard obsolete scheduled data. Time advances only for frames actually processed with bypass off. |
| Load valid project | Replace session including point and bypass. Start live history empty. Apply frozen recall semantics to held content. Notify controller from the same generation. |
| Failed load | Leave both active and marked sounds unchanged. Fresh instance retains defaults. Latch a visible recovery reason until acknowledged. |

## Ownership under load

Preallocate and touch pools before activation. The processing thread owns mutable DSP. Publish a small immutable descriptor for each committed session, referencing sealed capture banks. Use eight preallocated capture banks with roles for working, active held, point, incoming pair, a reader-pinned pair and spare. Serialize non-audio state readers and writers. Pin a published descriptor with a generation check and retry only on the non-audio side. A held bank shared with a point or reader must detach to a free bank before writes. Bound any detach copy to one ring, at most 130800 bytes of sample data (two 65400-byte reduced-stereo channels). Measure this path under repeated freeze/mark/release. Use validity generations for clears. No heap ownership destruction on audio.

Publish and retire indices with lock-free atomics and fixed-capacity mailboxes. Reserve state slots before acknowledging commands. If full, retain the last valid session and return a busy result for a new non-audio request. Never discard an accepted recall. Bound the display channel to a three-slot latest-snapshot mailbox for display, where skipping refreshes is harmless. The editor may stall indefinitely. Validate pool occupancy, audio progress and eventual display resynchronization under forced saturation.

### Spectral magnitude limit for v1

The project owner approved **536870912** (2²⁹, binary32 `0x4e000000`, inclusive) on 2026-12-16. Both active and marked spectra use this limit. Compatibility review is required to change it.

- Analysis stores clipped signed PCM16. The audited 4096-point ShyFFT forward transform is unnormalized. The window peaks at 1 and its absolute sum is 2581.963435. The triangle inequality bounds the ideal bin magnitude by 32768 × 2581.963435, or 84,605,778.
- Refresh below the accumulation branch uses convex updates. For accumulation the largest old gain at full weight is 0.85 and the largest new gain is 0.745. Partial bank weight scales both the loss and injection, preserving the same bound. From zero, repeated updates are bounded in exact arithmetic by 84,605,778 × 0.745 / 0.15, or about 420.21 million. The next power of two allows over 27% margin for transform, polar approximation and rounding. Enforce the ceiling on stored results and reject invalid stream values before use.
- Synthesis uses separate scratch. A pitch shift can concentrate bins and the glitch trail can multiply a held value by up to 1.01²⁰³². Even allowing all 2032 input bins at the limit to coalesce, this stays below 10²¹. Keep this temporary growth out of the banks. Bound the quantizer integer conversion and the overlap conversion before casting. The inverse path scales by 1/8192. Clipping each overlap contribution to ±65536 before adding a signed 16-bit sample preserves the clipped PCM16 result even under maximum cancellation.
- Reproduce with `ctest --test-dir build -R spectral_`. The independent audited transform in `tests/fixtures/SpectralExtremes.cpp` evaluates silence, impulse, DC, alternating rails, coherent square waves and a high-bin sinusoid over 160 hops in both bank layouts. Peak measured magnitude was 268,747,328. `tests/core/SpectralBounds.cpp` checks zero, both adjacent binary32 values, the endpoint and invalid numbers.
