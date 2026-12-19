#pragma once
#include "engine/Runtime.h"
#include "SpectralWork.h"
#include "engine/Quality.h"
#include "engine/Timing.h"
#include "engine/Motion.h"
#include "Character.h"
#include "clouds/dsp/looping_sample_player.h"
#include "clouds/dsp/wsola_sample_player.h"
#include "clouds/dsp/fx/pitch_shifter.h"
#include "clouds/dsp/sample_rate_converter.h"
#include "clouds/dsp/granular_sample_player.h"
#include "clouds/dsp/fx/diffuser.h"
#include "clouds/dsp/fx/reverb.h"
#include "stmlib/dsp/filter.h"
namespace cumulus {
struct Runtime::Impl {
    SpectralWork spectrum;
    unsigned hop{};
    void initSpectral();
    void spectral(clouds::Parameters&);
    Timing timing{};
    double bpm{120};
    Drift drift[3];
    // Size and Pitch (semitones) after drift, for the live Looping Delay's
    // pitch shifter.
    float shiftSize{},shiftPitch{};
    unsigned mode{};
    clouds::GranularSamplePlayer player;
    clouds::WSOLASamplePlayer stretcher;
    clouds::LoopingSamplePlayer looper;
    clouds::PitchShifter shifter;
    clouds::Correlator search;
    uint32_t correlation[390];
    uint16_t pitchMemory[4096];
    stmlib::Svf lp[2],hp[2];
    clouds::AudioBuffer<clouds::RESOLUTION_16_BIT> ring[2];
    unsigned quality{};
    clouds::AudioBuffer<clouds::RESOLUTION_8_BIT_MU_LAW> compact[2];
    int16_t storage[2][59392],tail[2][256];
    int8_t encoded[2][118784];
    clouds::SampleRateConverter<-2,45,clouds::src_filter_1x_2_45> down;
    clouds::SampleRateConverter<2,45,clouds::src_filter_1x_2_45> up;
    clouds::Diffuser diffuser;
    clouds::Reverb reverb;
    float diffusion[2048];
    uint16_t space[16384];
    stmlib::Svf filter[2];
    Tape tape;
    Limiter loopLimit{.8f},reverbLimit{.95f};
    clouds::FloatFrame input[32],output[32],feedback[32];
    float freezeLevel,blend;
    std::array<float,512> peaks;
    void updatePeak(unsigned);
    unsigned extent;
    uint64_t started,dropped;
    void initialize(uint32_t);
    void record(bool);
    void play(const RenderControls&,const Presses&,bool frozen,bool gate,const Presses* grid);
    void stretch(const clouds::Parameters&);
    void loop(const clouds::Parameters&);
    void inject(const RenderControls&,bool);
    void effects(const RenderControls&,bool);
};
}
