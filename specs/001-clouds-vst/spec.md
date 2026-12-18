# Feature Specification: Cumulus — a Clouds-inspired VST effect

**Feature Branch**: `main` (current workspace)

**Created**: 2026-12-16

**Status**: Draft

**Input**: Create a VST closely modeled on the supplied Mutable Instruments Clouds code. Make experimentation inviting to newcomers and artists. Support macOS and Windows, allowing Windows builds at the end. Use OpenStudio as the primary DAW on this Mac.

## Clarifications

### Session 2026-12-16

- Q: Which changes should musicians be able to record and replay in the DAW alongside the nine continuous controls, Freeze and Trigger? → A: Automate mode. Save recording quality with the project without exposing it to automation.
- Q: While Cumulus is bypassed, what should happen to recording history and effect tails? → A: Pause capture and tails, then resume where they left off.
- Q: When a musician reopens a project or recalls a return point with a frozen sound, how closely should playback resume? → A: Restore the frozen sound and musical timing, including any active tap interval. Restart playback with clear effect tails.
- Q: When a musician recalls a return point while the DAW is playing recorded automation, which settings should take priority? → A: Recall the whole sound immediately. Each control follows its next automation event without changing the recorded automation.
- Q: In Looping Delay, how long should the tapped rhythm last after the musician stops tapping? → A: Return to free timing after one capture length, even while frozen. Restoring an active tapped loop starts a fresh timeout.

## User Scenarios & Testing

### User Story 1 - Catch a sound and play it (Priority: P1)

A musician inserts Cumulus on a playing track. Short fragments of the track, called grains, overlap the original sound. The musician freezes a syllable, lets the singer continue and turns that syllable into a shifting texture by moving through it and changing pitch.

**Why this priority**: Capturing a sound and reshaping it by ear is the central Clouds experience.

**Independent Test**: In OpenStudio, insert the effect on a stereo recording of alternating words. Use the default sound, isolate the processed signal, freeze one word, change position, size and pitch, then release it.

**Acceptance Scenarios**:

1. **Given** a playing track, **When** a fresh instance opens, **Then** the original and an audible granular layer are present without selecting a preset, sending notes or adjusting controls.
2. **Given** a filled capture and fully wet output, **When** the artist freezes and the source changes, **Then** only captured material feeds new grains. Moving Position changes the region heard, Size changes fragment duration and Pitch transposes it. Releasing Freeze admits the new source.
3. **Given** a frozen sustained tone with feedback and reverb off, **When** Density moves from left through center to right, **Then** regular grains give way to no new automatic grains and then irregular grains. At center a single Trigger produces one grain after earlier grains finish.
4. **Given** a repeating percussion phrase, **When** the artist sweeps Texture, Spread, Feedback, Reverb and Dry/Wet separately, **Then** they can hear the shape soften into a wash, grains spread across the stereo field, repetitions build, tails lengthen and the direct sound return respectively.

---

### User Story 2 - Discover a sound through play (Priority: P1)

A first-time user sees where the last beat landed in a moving sound history. They drag across that beat to scatter it into tiny fragments, drag upward to stretch the fragments, then freeze the result. They can try an extreme variation and get back to the sound they liked.

**Why this priority**: A visible connection between gesture and sound gives a newcomer a first move and an experienced performer a playable surface.

**Independent Test**: Give a new user a playing drum loop and the open editor. Ask them to find a hit, turn it into a sustained texture, try a variation and recover the first texture without a manual.

**Acceptance Scenarios**:

1. **Given** a drum loop with separated hits, **When** a user watches the sound history and drags across a visible hit, **Then** the selected region follows the gesture, grain activity reflects the sound and the hit becomes audible in the wet signal.
2. **Given** the same selection, **When** the user drags vertically, **Then** the indicated grain length and Size value change together. The two individual controls can refine the gesture independently.
3. **Given** a frozen capture, **When** the user marks a return point, changes several controls and recalls it, **Then** the held material and settings return together without undoing changes elsewhere in the project.
4. **Given** an unfamiliar control, **When** the user points to or focuses it, **Then** they see the current value and a short description of what to listen for in this mode. A user can identify Freeze and the selected mode without relying on color.
5. **Given** recorded Position and Pitch changes at different times, **When** the musician recalls a return point before the next Position change, **Then** both values return immediately. Position follows its next event while Pitch retains its recalled value until its own next event. Both recorded automation lanes remain unchanged.

---

### User Story 3 - Reinterpret the same phrase (Priority: P2)

An artist familiar with Clouds compares its other voices, from a stretched vocal to a tapped delay and a frozen spectrum, without learning hidden button combinations.

**Why this priority**: These voices and their distinct control responses give the full module its musical range. The first two stories already deliver a playable granular effect.

**Independent Test**: Play a rhythmic vocal through each alternate mode. Use the gesture surface, Trigger and Freeze in each, then compare the result with the same performance through the reference.

**Acceptance Scenarios**:

1. **Given** captured speech, **When** the artist selects Stretch and triggers successive sweeps, **Then** playback moves through the phrase according to the trigger interval and target position, with independently adjustable pitch.
2. **Given** a pulse, **When** the artist taps twice a quarter-second apart with at least that much history in Looping Delay, **Then** echoes follow the tap interval. If the artist freezes the tapped loop and stops tapping, the tap indicator turns off after one usable capture length and Size and Pitch again govern the loop duration and speed. In a fresh untapped instance, Freeze makes a repeating loop whose start and length follow Position and Size.
3. **Given** a changing chord, **When** the artist freezes in Spectral, **Then** its frequency content holds while the artist warps it, shifts pitch and holds Trigger for a glitch effect. Releasing Trigger ends the glitch action without releasing Freeze.
4. **Given** a held phrase, **When** moving between Granular, Stretch and Looping Delay at unchanged quality, **Then** the phrase remains available. Crossing into or out of Spectral or changing recording quality visibly clears the capture and releases Freeze. The artist can recover a previously marked sound.

---

### User Story 4 - Keep the performance in a DAW project (Priority: P2)

A producer records a gesture, uses a second instance on another track, saves the project and returns later to finish the mix. They can export the performance with the editor closed.

**Why this priority**: A discovery becomes part of a finished song only if playback, recall and export preserve it. This is required for release on both platforms.

**Independent Test**: In a fresh project, automate a sweep and Freeze, save a second instance with a different held sound, close the DAW, reopen, play and export. Repeat the journey in Ableton Live on Windows during final qualification.

**Acceptance Scenarios**:

1. **Given** automation recording is enabled, **When** the artist drags diagonally and toggles Freeze, then switches from Granular to Stretch, **Then** both control movements, Freeze changes and the mode switch replay at their recorded musical positions with the editor closed.
2. **Given** two different held sounds, **When** the project reopens with silent inputs, **Then** each instance plays its own captured material at the saved settings. Bypassing one passes its original track without changing the other.
3. **Given** a saved performance, **When** the producer exports it offline, **Then** the export preserves the timing, pitch, stereo character, intended changes and effect tails heard during playback within the stated comparison limits.

### Edge Cases

- Freezing an empty history holds silence. Show that the capture is empty and how to resume recording. Never play residual material from a prior instance.
- At center Density, explain how to trigger a grain or restart automatic grains. Fully dry output and bypass must remain available even with an empty capture.
- After sustained high feedback, reducing Feedback and Reverb to zero and releasing Freeze must allow the sound to clear with silent input. Preserve intentional roughness without uncontrolled gain growth.
- Warn before a manual change that clears held material. An automated mode change into or out of Spectral must clear the capture and release Freeze visibly without prompting or interrupting playback.
- Bypass during a decaying echo, play a distinct hit, then re-enable the effect. The echo must resume from where it paused and the bypassed hit must be absent from the capture.
- Stopping, seeking, changing audio settings, reopening the editor or rapidly alternating bypass must leave controls responsive and held material intact unless the user requested a capture reset.
- Reject damaged or incompatible saved sounds without a crash or partially applied settings. Keep the last valid sound, or use the initial sound on a fresh load, and show a recovery message.

## Requirements

### Functional Requirements

- **FR-001**: Cumulus MUST appear as a VST3 audio effect on macOS and Windows. It MUST process a stereo track, accept mono source material on a stereo track and provide stereo output during playback and offline export.
- **FR-002**: A new instance MUST start in Granular, standard stereo quality, Freeze off, unshifted pitch, automatic grains active, zero feedback and an audible mix of direct and processed audio. It MUST require only track audio.
- **FR-003**: The effect MUST follow the supplied Clouds behavior for all four modes. Expose Position, Size, Pitch (−48 to +48 semitones with an exact unison setting), Density, Texture, Dry/Wet, Stereo Spread, Feedback, Reverb, Freeze and momentary Trigger. Show the four blend controls separately for immediate access. Indicate when a control has no effect in the current mode.
- **FR-004**: Granular MUST retain the regular and random sides of Density, the 47–53% band without automatic starts, increasing overlap toward both extremes, individual triggered grains, grain panning and the transition from grain shaping to diffusion above 75% Texture.
- **FR-005**: Stretch and Looping Delay MUST use Density for diffusion and Texture for filtering from low-pass through neutral to high-pass. Stretch MUST support triggered position sweeps. Looping Delay MUST support free and tapped delay, frozen looping and pitch changes that vary the speed of a free frozen loop but keep a tapped frozen loop on beat while tap timing is active. Show when tap timing is active. With no further taps, Looping Delay MUST return to free timing after one usable capture length at the selected quality, even during Freeze. Count only time spent processing audio with bypass off. Restoring an active tapped loop from a project or return point MUST start a fresh timeout of the same length.
- **FR-006**: Spectral MUST let users revisit stored spectra with Position, warp them with Size, transpose with Pitch, vary refresh and phase randomness with Density and simplify frequency levels with Texture. Freeze MUST hold spectral content and Trigger MUST act for the duration of a press.
- **FR-007**: Users MUST be able to trade stereo detail and fidelity for recording time using standard stereo, standard mono, reduced-fidelity stereo and reduced-fidelity mono. For the three audio-history modes, target approximately 1.0, 1.86, 4.09 and 7.42 seconds respectively. Match the reference spectral history separately. Show available history and the reset consequences described in Story 3. Recording quality is independent of the track layout.
- **FR-008**: Feedback, reverb, level, dry/wet balance and stereo image MUST follow the reference, including suppression of new feedback into a frozen recording and the changing reverb contribution during Freeze. Preserve natural tails and avoid added clicks, level jumps or uncontrolled feedback during transitions.
- **FR-009**: The main view MUST show incoming activity, captured history, active selection, processed activity, mode and Freeze state. In Granular, show grains where they read from the history. Freeze MUST stop the history advancing while playback activity continues. In other modes show the corresponding sweep, loop or spectral selection.
- **FR-010**: Users MUST be able to play Position horizontally and Size vertically in one drag, adjust each separately, read values and access mode-specific listening hints. Indicate both gesture directions before the first drag. Controls, visualization and DAW automation MUST agree even after reopening the editor.
- **FR-011**: Each instance MUST offer a single user-marked return point for settings, mode, quality and any frozen material. Recall MUST restore the whole marked sound immediately and leave the point available for repeated comparisons. During automation playback, each control MUST follow its next DAW event after recall. Recall itself MUST leave recorded automation unchanged. Clearly indicate an empty point. A separate reset MUST clear active history and restore the starting sound without erasing the point. A point marked while live restores controls and resumes live capture without restoring past audio.
- **FR-012**: The DAW MUST be able to record and replay the nine continuous controls in FR-003, Freeze, Trigger and mode. Recording quality MUST be saved with the project and MUST NOT be automatable. Each distinct Trigger press MUST request one onset in modes that respond to onsets. Holding Trigger MUST NOT generate repeated onsets. Release MUST end a held gate. Preserve event order within the supported processing resolution. When all grain voices are occupied, preserve active grains and discard excess requests without delayed starts. In Spectral, Trigger MUST follow the current gate state. Playback MUST work with a closed or unresponsive editor. Bypass MUST pass the time-aligned original audio, pause capture and effect tails, then resume both from their paused positions when disengaged. Setting Dry/Wet fully dry MUST leave processing running.
- **FR-013**: Projects MUST retain each instance’s mode, quality, values, Freeze status, held material and return point independently. Both project reopening and return-point recall MUST restore a frozen sound’s musical timing, including any active tap interval. On either form of frozen recall, playback MUST restart without resuming the old playback position, active grains, echo tails or reverb tails. Live, unfrozen history need not persist. Previously released sounds and automation MUST remain usable in subsequent versions.
- **FR-014**: Playback and export MUST tolerate rapid automation, transport and audio configuration changes, repeated loading and independent instances without hangs, corrupt output, cross-talk or audible dropouts. Timing compensation MUST agree with measured delay. Invalid state MUST follow the recovery behavior above.
- **FR-015**: Use the [designated patched OpenStudio Release](research.md#designated-mac-host) as the primary DAW for macOS development and qualification. Verify discovery, insertion, editing, automation, bypass, recall and export in that host. Use Ableton Live as the alternate qualification DAW and repeat the same checks on Windows. Windows builds and Ableton Live checks MAY wait until final qualification. Both platforms MUST pass before release.
- **FR-016**: Fidelity assessment MUST compare repeatable performances against the supplied Clouds source using isolated hits, sustained tones and musical passages. Include static controls, sweeps, triggers, freeze entry and exit, feedback decay and mode transitions. Check at least three repeatable random sequences where applicable. Document each intentional audible departure, its musical purpose and its acceptance evidence.

### Key Entities

- **Sound** — The active mode, recording quality, musical controls and Freeze state of one instance.
- **Capture** — The recent audio or spectral history belonging to that instance. A frozen capture retains its musical timing, including any active tap interval, and remains playable independently of incoming audio.
- **Return point** — One saved sound and its frozen capture, if present, recoverable after further experimentation.
- **Performance** — Control movements, presses and mode changes recorded on the DAW timeline, including the two movements from a single drag.

## Success Criteria

### Measurable Outcomes

- **SC-001**: At least four of five people new to Clouds, including at least two practicing artists in the group, can freeze a recognizable hit, reshape it and return to live input within two minutes of seeing the open effect on a playing track, without coaching.
- **SC-002**: Within five minutes, at least four of those five can mark a sound, make a distinct variation and recover the marked sound. At least four rate “I wanted to keep exploring” 4 or 5 out of 5 and identify a gesture they would use again.
- **SC-003**: Across all four modes and recording qualities, matched examples stay within 1 dB of reference root-mean-square level per active channel, 10 cents of reference pitch on stable pitched tones, 5 ms of repeatable onset or echo timing and 10% of reference capture duration and time for a decaying tail to fall 40 dB. Compare corresponding active passages at original levels after aligning fixed delay. For random grains compare average event rate and left/right energy balance across runs within 10% and 1 dB respectively, instead of matching individual starts.
- **SC-004**: Every transition comparison passes without unexplained new clicks, abrupt gain changes or runaway growth. Where measurements leave doubt, two listeners review aligned, loudness-matched excerpts and agree that the change preserves the reference attack, motion and release or identify a documented, approved difference.
- **SC-005**: On each supported platform, ten consecutive save, close, reopen and export cycles with two different instances restore all saved controls, return points and frozen sources correctly. For both project reopening and return-point recall, a frozen loop tapped at 250 ms repeats within 5 ms of that interval while tap timing is active. At each recording quality, measure the time from the last tap or restoration to the return to free timing, excluding bypassed audio. It must match the usable capture length within 5 ms. No pre-recall echo or reverb tail outside the capture is audible. Replayed automation and exported sound meet the applicable timing and sound limits in SC-003.
- **SC-006**: On each platform, a 30-minute performance with two active instances, rapid control changes and repeated editor opening and closing completes with zero missed audio deadlines, dropouts, hangs or crashes. Measured and reported delay agree to within one sample. All required host journeys pass on the release build.
- **SC-007**: For each edge case above, the stated recovery succeeds in every supported configuration. In particular, a reset followed by silence yields no old audio, and all damaged-state trials retain either the previous valid sound or the initial sound.

## Assumptions

- Cumulus is the product name. VST means VST3 for this release. The initial scope is an insert effect on stereo tracks. Standalone operation, other plug-in formats, hardware calibration, physical control-voltage connections and third-party firmware modes are outside scope.
- The musical reference is `/Users/oberon/Projects/coding/public/eurorack/clouds` at eurorack revision `f4cfa7697095a28d292bff758beb51deb49b5a86`. Its companion `stmlib` checkout is empty on this Mac. Preparing reference comparisons requires the matching dependency. No physical module is assumed.
- All four stock modes and quality choices are included for close musical correspondence. The interactive history, visible blend controls and return point are desktop additions to support exploration. Exact panel appearance and hardware button sequences are outside scope.
- The project pins its own patched OpenStudio 0.1.09 Release. Keep prior results from the system installation separate. Record any host limitation explicitly. Supplementary tests do not establish that an unverified OpenStudio journey passed.
- The comparison limits and user-study targets are proposed acceptance thresholds. Planning will identify the supported systems, audio settings, reference machines, performance budgets and repeatable test material before implementation. Routine checks follow the project constitution. First-use observation addresses discoverability and enjoyment, and needs repeating when the relevant interaction or initial sound changes.
