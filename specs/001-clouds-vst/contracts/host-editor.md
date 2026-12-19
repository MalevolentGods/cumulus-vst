# VST3 and editor contract v1

[Plan](../plan.md) · [State](state.md) · [Model](../data-model.md)

## Module

`Cumulus.vst3` exposes Cumulus, category `Fx|Delay`. Reserve processor FUID `7044BEB7-D998-44DD-80E7-D12F065A7357` and controller FUID `AB44F18F-7A6F-408E-8A28-9DB98B74C260` using SDK FUID construction on both platforms. Compare factory identities in SDK canonical form. Keep these IDs and the parameter mappings stable across releases.

One stereo main input and one stereo main output, planar 32-bit float, in-place or separate, no MIDI or sidechain required. Dual-mono input is valid. Respect silence flags without suppressing held or decaying sound. Negotiate unsupported buses, rates and precision explicitly before processing, leaving prior valid configuration intact. Accept real-time, prefetch and offline processing. Use the [plan matrix](../plan.md#qualification-matrix-and-budgets).

Report `round(0.004 × host rate)` samples (176, 192, 384). Measure at dry and bypass endpoints. Keep latency invariant across mode, quality, Freeze, editor and buffer changes. Declare `kInfiniteTail` because frozen playback can persist. Specify an explicit export interval including release and decay in every fixture.

## Stable parameters

All except Bypass constitute the 12 musical automation lanes. All IDs below are decimal. Continuous parameters have zero steps and normalized range [0,1]. Defaults are design choices for first-use tests.

| ID | Parameter | Default normalized | Host display and behavior |
|---:|---|---:|---|
| 100 | Position | 0.20 | 0–100%, newest toward older audio, or first to last spectral bank |
| 101 | Size | 0.40 | 0–100%, show effective duration or warp alongside |
| 102 | Pitch | 0.50 | 96 × value − 48 semitones, exact 0 at midpoint, signed readout and unison reset |
| 103 | Density | 0.20 | 0–100%, regular automatic starts at default |
| 104 | Texture | 0.50 | 0–100% |
| 105 | Dry/Wet | 0.45 | 0–100% wet, transparent delayed original at zero |
| 106 | Stereo Spread | 0.35 | 0–100%, active only in Granular |
| 107 | Feedback | 0 | 0–100% |
| 108 | Reverb | 0 | 0–100% |
| 109 | Freeze | 0 | one step, latching |
| 110 | Trigger | 0 | one step, momentary down/up |
| 111 | Mode | 0 | three steps, Granular, Stretch, Looping Delay, Spectral in that order |
| 112 | Bypass | 0 | one step, dedicated host `kIsBypass` switch, independent of the point |
| 113 | Sync | 0 | one step. Granular: Density picks beat divisions (left) or a 1/16 grid with chance (right) at the host tempo. Looping Delay: Position and Size pick note values. Inactive in Stretch and Spectral. Added in state v2 ([BEADS_UPDATE.md](../../../BEADS_UPDATE.md)). |
| 114 | Position Scatter | 0.50 | −100 % to +100 %. Left of center drifts Position slowly (all modes); right of center gives each grain its own Position (Granular). Added in state v2. |
| 115 | Size Scatter | 0.50 | As 114, for Size. Added in state v2. |
| 116 | Pitch Scatter | 0.50 | As 114, for Pitch; full scatter spreads grains ±12 semitones. Added in state v2. |
| 117 | Tape | 0 | 0–100 %. Wow, flutter and a lowpass on the wet signal, and saturation in the feedback loop. Zero leaves the sound untouched. All modes. Added in state v3. |
| 118 | Feedback Boost | 0 | 0–100 %. Raises the feedback loop gain up to three times, held by a limiter and soft clip in the loop and a limiter before the reverb. Zero leaves the sound untouched; Feedback (107) keeps its range. All modes. Added in state v3. |
| 119 | Envelope | 0.50 | −100 % to +100 %. Moves each grain's envelope peak toward the start (left, percussive) or the end (right, reverse); center keeps the Texture shape exactly. Granular only. Added in state v4. |

Quantize discrete values to nearest step with ties upward. Clamp finite host edits to range. Ignore non-finite edits and flag them in test diagnostics. Exclude quality, Mark, Recall and Reset from the parameter list. Quality is project and point state only.

## Processing and automation order

1. At the first available processing boundary apply the pending session transaction as one unit. When inactive, commit under exclusive lifecycle ownership so a stopped project can save before the first callback. Do not wait for audio from a state or UI method.
2. For each block merge ordered per-ID queues by sample offset. Interpolate continuous segments from the preceding point (previous block value at −1 when implicit). An absent lane holds its value. After point recall, hold each restored value through the sample before its next explicit event, then resume normal interpolation on that lane. Hosts may resend a value at offset zero. Treat that as an event and record actual queues during qualification.
3. At equal offsets apply bypass and mode first, then continuous values, Freeze and Trigger. A destructive switch forces Freeze off at that offset. A later explicit on can freeze again. Preserve ordered Trigger edges, including a press and release in one block. A repeated high cannot retrigger. One rising edge requests one onset. Gate duration controls Spectral. Map offsets with the same fractional clock as audio. Update the source controls at 1 ms boundaries, retain edges between boundaries and test different host partitions. Never defer a whole block of events to its end.
4. Route each bypassed input frame only to the aligned original path. Delay the bypass selection by the same latency. Wet time counts enabled frames only. Preserve queued pre-bypass output in order, then resume where paused. A press wholly within bypass must not inject a delayed onset. Zero-frame calls update parameters without dereferencing missing buses or advancing DSP, retaining legitimate pending edges.
5. Bound queue traversal to 20 public IDs and up to two points per sample per lane (minimum two for a flush). Use fixed cursors. For malformed or excess traffic retain the last accessible valid value within a bounded lookup, safely release an uncertain gate, count overflow and publish a warning. Test that valid dense input never overflows, that malformed input cannot stall processing and that the next valid block recovers.

### Trigger bursts

Retain ordered press and release edges within each 1 ms quantum in fixed-capacity storage sized for valid traffic under rule 5. Carry pending edges across host block boundaries. Apply the bypass rule before dispatch. At equal offsets preserve the order within the Trigger queue.

- In Granular, service each onset request in order. Start one grain if a voice is available under the [quality limit](../data-model.md#capture). Otherwise discard that request and increment a saturating diagnostic counter. Never allocate extra voices, steal a voice or queue a retry. Voice exhaustion is distinct from malformed host traffic.
- In Stretch and Looping Delay, apply the reference timing rules to successive edges in order. In Spectral, use the gate state at each applicable processing boundary.
- Compare the resulting schedule with the independent reference and record any departures and musical rationale in the difference register.

## Editor

Open directly on the playable history. Place input and processed meters beside it. Label the selected mode and show a distinct latched Freeze symbol and text. Keep all four blend controls separately visible. Before interaction, label horizontal Position and upward Size. In time modes show newest audio on the right, older on the left. Use actual read limits to map a horizontal hit to Position. Move up to increase Size, with individual keyboard-focusable controls for both axes. Show valid duration, remaining capacity and the selected region. Spectral labels bank position instead of seconds.

| Mode | History overlay and listening cues |
|---|---|
| Granular | Draw active reads where grains play, including size and pitch constraints. Density below 47% is regular, 47–53% inclusive waits for Trigger, above 53% is random. More overlap toward the ends. Texture shapes windows through 75%, then adds diffusion. Spread widens grain placement. |
| Stretch | Draw the sweep toward Position. Trigger sets sweep duration from its interval. Size changes window length and Pitch tunes independently. Density diffuses. Texture moves from low-pass through neutral to high-pass. |
| Looping Delay | Draw the delay read or frozen loop, duration and active tap interval. Show when taps override delay or loop length. Position sets free delay or frozen start. Size controls free frozen length and pitch-shifter window when applicable. Pitch sets free frozen speed, otherwise shifts pitch. Density and Texture work as in Stretch. |
| Spectral | Show stored banks and selection. Size warps, Pitch transposes, Density changes refresh and phase randomness, Texture reshapes levels. Trigger holds glitch until release. Frozen magnitudes stay fixed while output moves. |

Show the value and a short mode-specific listening hint on hover or focus. Indicate inactive controls with text, retaining their saved values. Explain suppressed feedback writes and the reverb contribution during Freeze. Offer “Release Freeze to record” on empty hold and “Trigger or move Density” at center in Granular. Mark, Recall and Reset are distinct. Disable empty Recall with a visible reason. Warn before manual loss of held material, including reset. Cancel sends no edit. Automated clears display a persistent reason without a modal prompt. Show recovery and busy messages from the processor.

## Communication

- Send `beginEdit` on gesture start, `performEdit` on changes and `endEdit` on release or cancel for each touched parameter. Pair Position and Size at matching gesture times, using host group edits where supported. Release Trigger on pointer loss, focus loss or editor close after a manual press. Never release a host-owned gate merely because the editor closes.
- Exchange versioned commands over `IConnectionPoint` on the UI thread. A request carries sequence, generation, operation and optional quality. Return applied generation, pending, busy, empty, stale or invalid. Recheck destructive confirmations against the current held capture identity and mode, so an unrelated moving lane never prevents confirmation. Use one outstanding command per instance. Poll for state and bounded display snapshots at up to 30 Hz. Reject stale replies and refresh on reopen. No controller pointer, host notification or UI call in DSP.
- On committed internal changes synchronize controller values, signal `kParamValuesChanged` where needed and mark project state dirty via supported host facilities. Recall sends no gesture or automation write. Compare recorded lane data before and after. Missing connection support, synthetic lane edits or failure to preserve a point in the primary host are qualification failures.
