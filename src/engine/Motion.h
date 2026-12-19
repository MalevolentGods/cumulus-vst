#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Tempo sync and per-grain randomness, after Mutable Instruments Beads.
// See BEADS_UPDATE.md. Everything here is plain arithmetic on preallocated
// state, safe for the audio thread.
namespace cumulus {
// Host transport for one callback. Missing fields fall back to a free-running
// grid at 120 BPM.
struct Transport {
    double tempo{120}, beats{};
    bool tempoValid{}, beatsValid{}, playing{};
};

// Note values in quarter notes, shortest first.
inline constexpr double noteValues[]={1/8.,1/6.,1/4.,1/3.,1/2.,2/3.,1,4/3.,2,4};
// Granular grid steps chosen by Density left of center, slowest first.
inline constexpr double gridSteps[]={4,2,1,1/2.,1/3.,1/4.,1/6.,1/8.};

// Grid step in quarter notes for Density with Sync on. Zero at the center,
// where only Trigger starts grains. Right of center uses a 1/16 grid.
constexpr double gridStep(double density) {
    if(density>.53) return 1/4.;
    if(density>=.47) return 0;
    int index=int((.47-density)/.47*8);
    return gridSteps[std::clamp(index,0,7)];
}
// Chance that a grid step starts a grain.
constexpr double gridChance(double density) {
    return density>.53?std::min(1.,(density-.53)/.47):density<.47?1.:0.;
}
inline double safeTempo(const Transport& t) {
    return t.tempoValid && std::isfinite(t.tempo) && t.tempo>0?std::clamp(t.tempo,20.,999.):120.;
}

// Finds the host frames where a grid step begins. Follows the host's musical
// position while the transport plays and free-runs at the tempo otherwise.
class BeatGrid {
    double beat{}, last{}, increment{120/60./48000};
    bool fresh=true;
    static double index(double b,double step) {return std::floor(b/step+1e-9);}
public:
    void reset() {*this={};}
    void begin(const Transport& t,int rate) {
        increment=safeTempo(t)/60./std::max(1,rate);
        if(!t.playing || !t.beatsValid || !std::isfinite(t.beats)) return;
        // Hosts round the musical position. Ignore tiny steps back so a step
        // that just fired cannot fire again.
        if(!fresh && t.beats<beat && beat-t.beats<1e-3) return;
        // Any other jump (a seek, a loop or starting from free-running) is a
        // new start: fire only if it lands on a step line.
        if(std::abs(t.beats-beat)>=1e-3) fresh=true;
        beat=t.beats;
    }
    // Advance one host frame. True when a step of `step` quarter notes
    // begins in this frame. A step of zero only keeps time.
    bool next(double step) {
        bool tick=false;
        if(step>0) {
            if(fresh) tick=beat-index(beat,step)*step<increment;
            else tick=index(beat,step)!=index(last,step);
        }
        fresh=false;
        last=beat;
        beat+=increment;
        return tick;
    }
    double position() const {return beat;}
};

// Synced Looping Delay: the note value a control picks, in core frames, or
// zero when no note value fits the buffer.
inline double noteFrames(double control,double tempo,double coreRate,double longest) {
    double beat=60./tempo*coreRate;
    int fit=0;
    while(fit<10 && noteValues[fit]*beat<=longest) ++fit;
    if(!fit) return 0;
    int pick=std::min(fit-1,int(control*fit));
    return noteValues[pick]*beat;
}

// A slow, smooth random walk in [-0.5, 0.5], starting at zero. One new
// target about every three seconds when advanced once per millisecond.
class Drift {
    float from{}, to{}, phase{1};
public:
    void reset() {*this={};}
    template<class Random> float next(Random& random) {
        phase+=1/3000.f;
        if(phase>=1) {
            phase-=1;
            from=to;
            to=random.GetFloat()-.5f;
        }
        float s=phase*phase*(3-2*phase);
        return from+(to-from)*s;
    }
    float value() const {float s=phase*phase*(3-2*phase); return from+(to-from)*s;}
};
}
