#pragma once
#include <array>

namespace cumulus {
// Factory presets set the mode, the nine dials (normalized, same order as
// the parameters 100–108), Sync, scatter, Tape, Feedback boost and Envelope.
// They never change quality,
// Freeze or held audio.
struct Preset {
    const char* name;
    int mode;  // 0 Granular, 1 Stretch, 2 Looping Delay, 3 Spectral
    std::array<double,9> values;  // Position Size Pitch Density Texture Dry/Wet Spread Feedback Reverb
    // Tempo sync and Position, Size and Pitch scatter (parameters 113–116).
    bool sync=false;
    std::array<double,3> scatter{.5,.5,.5};
    // Tape and Feedback boost (parameters 117 and 118).
    double tape=0,boost=0;
    // Grain Envelope (parameter 119): .5 keeps the Texture shape.
    double envelope=.5;
};

// Pitch is −48…+48 st, so .5 is unison and each semitone is 1/96.
constexpr double semitones(double st) {return .5+st/96;}

inline constexpr Preset presets[]={
    {"Init",              0,{.20,.40,semitones(0),  .20,.50,.45,.35,.00,.00}},
    {"Shimmer Cloud",     0,{.35,.55,semitones(12), .80,.70,.60,.80,.35,.55}},
    {"Grain Rain",        0,{.60,.15,semitones(0),  .92,.30,.55,1.0,.10,.20}},
    {"Octave Drone",      0,{.50,.90,semitones(-12),.12,.85,.70,.50,.50,.60}},
    {"Subtle Thickener",  0,{.10,.30,semitones(0),  .75,.50,.25,.60,.00,.15}},
    {"Tape Stretch",      1,{.40,.70,semitones(-5), .40,.50,.80,.40,.20,.30}},
    {"Dusty Echo",        2,{.45,.50,semitones(0),  .30,.35,.40,.30,.55,.25}},
    {"Fifth Ladder",      2,{.30,.40,semitones(7),  .50,.55,.45,.60,.60,.35}},
    {"Frozen Spectrum",   3,{.50,.50,semitones(0),  .20,.40,.80,.50,.30,.50}},
    {"Glitch Prism",      3,{.70,.80,semitones(12), .85,.70,.65,.70,.20,.40}},
    // Beads additions (BEADS_UPDATE.md): 1/16 grains on the beat, grains
    // scattered through the buffer and pitch, and a delay that drifts.
    {"Tempo Stutter",     0,{.15,.25,semitones(0),  .15,.30,.60,.70,.15,.20},true},
    {"Scattered Light",   0,{.40,.50,semitones(12), .80,.65,.60,.90,.30,.60},false,{.85,.70,.80}},
    {"Wandering Echo",    2,{.35,.50,semitones(0),  .30,.40,.45,.50,.50,.30},false,{.20,.50,.35}},
    // A worn cassette echo, and a loop that rings on by itself.
    {"Worn Cassette",     2,{.40,.55,semitones(0),  .30,.30,.45,.45,.60,.20},false,{.50,.50,.50},.75},
    {"Endless Bloom",     1,{.45,.70,semitones(0),  .50,.55,.70,.70,.85,.45},false,{.50,.50,.50},.25,.70},
    // Plucked percussive grains, and grains that swell in reverse.
    {"Plucked Grains",    0,{.30,.35,semitones(0),  .30,.60,.55,.80,.10,.25},false,{.65,.55,.50},0,0,.08},
    {"Reverse Swells",    0,{.45,.80,semitones(-12),.70,.70,.65,.70,.30,.55},false,{.60,.60,.50},.20,0,.95},
};
inline constexpr int presetCount=int(std::size(presets));
}
