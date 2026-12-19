#pragma once
// Tape character and feedback safety (BEADS_UPDATE.md, items 3 and 4).
// Written for Cumulus after the behaviour of Mutable Instruments Beads; no
// Beads code is copied. Everything here is preallocated and bounded, and
// every stage is skipped outright at its default so existing renders stay
// bit-identical.
#include "clouds/dsp/frame.h"
#include "stmlib/dsp/dsp.h"
#include "stmlib/dsp/filter.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace cumulus {

// Soft saturation blended in by drive. Drive 0 is an exact pass-through;
// small signals keep unity gain, and at drive 1 a full-scale peak comes out
// about 2 dB lower and rounded.
inline float saturate(float x,float drive) noexcept {
    if(!(drive>0.f)) return x;
    return x+drive*(stmlib::SoftClip(x)-x);
}

// Wow, flutter and a gentle lowpass on the wet signal at the 32 kHz core rate.
// The modulated delay is zero at amount 0 and grows with it, so turning Tape
// up from zero never jumps.
class Tape {
public:
    static constexpr float rate=32000.f;
    static constexpr unsigned length=512;
    void init(uint32_t seed) noexcept {
        for(auto& f:line) f={0.f,0.f};
        head=0;
        wow=flutter=0;
        countdown=0;
        active=false;
        random=seed*2654435761u+0x9e3779b9u;
        for(auto& f:tone) f.Init();
        target=next();
        wander=target;
    }
    // Processes n frames in place. Amount 0 only keeps the delay line fed.
    void process(clouds::FloatFrame* x,unsigned n,float amount) noexcept {
        if(!(amount>0.f)) {
            for(unsigned i=0;i<n;++i) write(x[i]);
            active=false;
            return;
        }
        if(!active) {
            for(auto& f:tone) f.Init();
            active=true;
        }
        // A new wow depth target every two seconds or so, approached slowly.
        countdown-=int(n);
        if(countdown<=0) {
            countdown=int(rate*(1.5f+next()));
            target=next();
        }
        float hz=12000.f*std::pow(4000.f/12000.f,amount);
        tone[0].set_f_q<stmlib::FREQUENCY_ACCURATE>(hz/rate,.7f);
        tone[1].set(tone[0]);
        // Wow up to 2.5 ms deep at about half a hertz, flutter 0.12 ms at 7 Hz.
        float wowDepth=amount*.0025f*rate*(.6f+.4f*wander);
        float flutterDepth=amount*.00012f*rate;
        // The tone filter fades in over the first quarter, so small amounts
        // stay close to the untouched signal.
        float mix=std::min(1.f,4.f*amount);
        for(unsigned i=0;i<n;++i) {
            write(x[i]);
            wander+=.00002f*(target-wander);
            wow+=(.45f+.2f*wander)/rate;
            flutter+=7.f/rate;
            if(wow>=1.f) wow-=1.f;
            if(flutter>=1.f) flutter-=1.f;
            float delay=wowDepth*(1.f-std::cos(6.2831853f*wow))*.5f
                       +flutterDepth*(1.f-std::cos(6.2831853f*flutter))*.5f;
            auto y=read(delay);
            float l=tone[0].Process<stmlib::FILTER_MODE_LOW_PASS>(y.l);
            float r=tone[1].Process<stmlib::FILTER_MODE_LOW_PASS>(y.r);
            x[i].l=y.l+mix*(l-y.l);
            x[i].r=y.r+mix*(r-y.r);
        }
    }
private:
    clouds::FloatFrame line[length]{};
    unsigned head{};
    float wow{},flutter{},wander{},target{};
    int countdown{};
    uint32_t random{1};
    bool active{};
    stmlib::Svf tone[2];
    float next() noexcept {
        random=random*1664525u+1013904223u;
        return float(random>>8)/16777216.f;
    }
    void write(const clouds::FloatFrame& f) noexcept {
        head=(head+1)%length;
        line[head]=f;
    }
    clouds::FloatFrame read(float delay) const noexcept {
        unsigned whole=unsigned(delay);
        float frac=delay-float(whole);
        auto a=line[(head+length-whole)%length];
        auto b=line[(head+length-whole-1)%length];
        return {a.l+frac*(b.l-a.l),a.r+frac*(b.r-a.r)};
    }
};

// Peak limiter: instant attack, smooth release, unity gain while the peak
// stays under the threshold.
class Limiter {
public:
    explicit Limiter(float threshold=1.f,float release=.9995f):threshold(threshold),release(release) {}
    void reset() noexcept {envelope=0;}
    float gain(float l,float r) noexcept {
        float peak=std::max(std::abs(l),std::abs(r));
        envelope=std::max(peak,envelope*release);
        return envelope>threshold?threshold/envelope:1.f;
    }
    void process(clouds::FloatFrame* x,unsigned n) noexcept {
        for(unsigned i=0;i<n;++i) {
            float g=gain(x[i].l,x[i].r);
            x[i].l*=g;
            x[i].r*=g;
        }
    }
private:
    float threshold,release,envelope{};
};
}
