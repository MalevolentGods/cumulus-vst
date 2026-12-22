# Cumulus

**A granular texture processor by Malevolent Gods.**

Cumulus is a stereo VST3 effect for macOS and Windows built around the
granular DSP of the Mutable Instruments Clouds module. It keeps listening to
whatever runs through it. Turn it into clouds of grains, slow smears,
tempo-locked loops or frozen spectral pads, then grab a moment and keep
playing with it.

It adds things a plug-in can do that the hardware couldn't: tempo sync to
your DAW, per-grain randomness, tape character, safer self-oscillating
feedback, percussive and reverse grain shapes, a visual history of the audio
it hears, and presets.

## Install

Download the latest zip for your platform from the
[Releases](https://github.com/MalevolentGods/cumulus-vst/releases) page.

| Platform | Copy `Cumulus.vst3` to |
|---|---|
| macOS 14 or later (Apple silicon) | `~/Library/Audio/Plug-Ins/VST3/` (just you) or `/Library/Audio/Plug-Ins/VST3/` (all users) |
| Windows 10/11 (x64) | `C:\Program Files\Common Files\VST3\` |

Then rescan plug-ins in your DAW. On Windows the plug-in is a single
`Cumulus.vst3` file; on macOS it is a bundle, which Finder shows as one
item.

Cumulus is an audio effect: put it on an audio track, a bus or a return. A
fresh instance is audible straight away, with no preset or notes needed.

## The Window

### History

The strip at the top shows the last few seconds of audio Cumulus has
recorded, oldest on the left. The highlighted box is what you're hearing:
drag it sideways to move **Position**, drag up and down to change **Size**,
or use the arrow keys. Grains show as markers inside the box.

### Modes

| Mode | What it does |
|---|---|
| **Granular** | Plays many short grains from the history. The classic Clouds cloud. |
| **Stretch** | Time-stretches the history smoothly, with Pitch independent of speed. |
| **Looping Delay** | A delay that turns into a loop when frozen, with a pitch shifter. |
| **Spectral** | Freezes and reshapes the spectrum: pads, glitches and odd tunings. |

### Grain

| Control | What it does |
|---|---|
| **Position** | How far back in the history to play from. |
| **Size** | Grain, window or loop length. |
| **Pitch** | ±48 semitones. Double-click for unison. |
| **Density** | In Granular: left of center, regular grains that get faster; right, random grains that get denser. At center, grains only start when you press Trigger. |
| **Texture** | Grain shape and softness. Past three quarters it adds diffusion. In Stretch and Looping Delay it is a lowpass-to-highpass tone control. |
| **Envelope** | Granular only. Left gives plucked, percussive grains (sharp attack, falling tail). Right gives reverse grains that swell and cut off. Center keeps the Texture shape. |

### Atmosphere

| Control | What it does |
|---|---|
| **Dry / Wet** | Balance between your signal and Cumulus. |
| **Spread** | Stereo width of the grains (Granular). |
| **Feedback** | Sends the output back into the history. |
| **Boost** | Pushes feedback up to three times further, into long self-sustaining tails. A limiter keeps it from blowing up. |
| **Reverb** | The built-in Clouds reverb. |
| **Tape** | Wow, flutter, a darker tone and loop saturation, like a worn cassette. |

### Motion

| Control | What it does |
|---|---|
| **Sync** | Locks Cumulus to your DAW tempo. In Granular, Density picks the note value: from 4 bars down to 1/32 left of center, or a 1/16 grid where each step fires by chance right of center. In Looping Delay, Position and Size pick delay times and loop lengths in note values. |
| **Position / Size / Pitch scatter** | Right of center, each grain gets its own random value; full Pitch scatter spreads grains ±12 semitones. Left of center, the control drifts slowly on its own instead, which works in every mode. Center is off. |

### Buttons

- **Freeze** stops recording, so you can play with what's already there. In
  Looping Delay it captures a loop.
- **Trigger** starts a grain by hand, taps a tempo in Stretch and Looping
  Delay (press twice), or holds a glitch in Spectral.
- **Quality** trades sound quality for recording time:

  | Quality | History length |
  |---|---|
  | Standard stereo | about 1 second |
  | Standard mono | about 1.9 seconds |
  | Reduced stereo | about 4.1 seconds |
  | Reduced mono | about 7.4 seconds |

  Changing quality clears the history.
- **Bypass** passes your signal straight through.

### Memory

- **Mark** saves the current sound as a return point, including frozen audio.
- **Recall** jumps back to the mark. Controls under automation follow their
  next automation point afterwards.
- **Reset** returns every control to its default and clears the held audio.

Recall and Reset ask for a second click when they would replace frozen audio.

The line at the bottom of the window explains whatever you point at.

## Presets

The **Preset** menu at the top has 17 factory presets: Init, Shimmer Cloud,
Grain Rain, Octave Drone, Subtle Thickener, Tape Stretch, Dusty Echo, Fifth
Ladder, Frozen Spectrum, Glitch Prism, Tempo Stutter, Scattered Light,
Wandering Echo, Worn Cassette, Endless Bloom, Plucked Grains and Reverse
Swells.

Choose **Save preset…** to save your own. They appear under **User** in the
same menu and are stored as small text files:

- macOS: `~/Library/Audio/Presets/Malevolent Gods/Cumulus/User/`
- Windows: `%APPDATA%\Malevolent Gods\Cumulus\Presets\User\`

Presets store control settings only. Loading one never changes Quality or
the audio Cumulus holds. Saving your DAW project stores everything,
including frozen audio and your mark.

## Automation and projects

Every control can be automated. Projects saved with older versions of
Cumulus open and sound the same in newer ones. New controls start at
settings that leave the old sound unchanged.

Cumulus reports a small, fixed latency to the host, so it stays in time with
your other tracks.

## Building from source

You need Git, CMake 3.25 or newer and Python 3.11 or newer. On macOS install
the Xcode command-line tools; on Windows use a Visual Studio 2022 x64
developer prompt (and `py -3` instead of `python3`).

```sh
git clone https://github.com/MalevolentGods/cumulus-vst.git
cd cumulus-vst
python3 tools/validate.py --profile fast
```

That configures, builds and runs the regression checks. The first run needs
network access to fetch the pinned VST3 SDK and Clouds reference sources.
The plug-in ends up at `build/scan/Cumulus.vst3`; copy it to your VST3
folder yourself. Developer notes are in `CLAUDE.md` and
`specs/001-clouds-vst/`.

## License

Cumulus is released under the [MIT License](LICENSE). The third-party code
it includes keeps its own licenses (MIT for Clouds and the VST3 SDK, BSD for
VSTGUI); see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Credits

Cumulus adapts the Clouds DSP by Émilie Gillet / Mutable Instruments (MIT
license). Tempo sync, scatter, tape character, the feedback limiter and the
grain envelope shapes follow the design of Mutable Instruments Beads. It is
built on the Steinberg VST3 SDK and VSTGUI. Full notices are in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Cumulus is not affiliated with or endorsed by Mutable Instruments. VST is a
registered trademark of Steinberg Media Technologies GmbH.
