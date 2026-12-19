#include "Clouds.h"
#include "engine/SpectralBounds.h"
#include "stmlib/dsp/atan.h"
#include "stmlib/dsp/units.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace cumulus {
namespace {
// Compose the original LCG's affine map by squaring. Reserve exactly the
// samples that the live, frozen and gated paths will consume this hop.
uint32_t skip(uint32_t seed,unsigned count) {
    uint32_t a=1664525,b=1013904223;
    for(;count;count>>=1) {
        if(count&1) seed=a*seed+b;
        b*=a+1;
        a*=a;
    }
    return seed;
}
}

void SpectralWork::init(unsigned q) {
    quality=q;
    oscillator.Init();
    for(unsigned i=0;i<256;++i)
        for(int k=0;k<8;++k) bit_rev[i]|=((i>>k)&1)<<(7-k);
}
void SpectralWork::begin(const clouds::Parameters& p,stmlib::Random& stream) {
    ++revision;
    job.params=p;
    job.seed=stream.state();
    auto q=qualities[quality];
    if(!p.freeze) {
        float selected=p.position*(q.banks-1);
        unsigned index=unsigned(selected);
        mask|=1u<<index;
        if(selected>index) mask|=2u<<index;
    }
    for(unsigned c=0;c<q.channels;++c) {
        job.algorithms[c]=algorithms[c];
        unsigned draws=bins;
        if(!p.freeze && p.spectral.refresh_rate<.5f) draws+=bins;
        if(p.gate) {
            constexpr unsigned glitchDraws[]={bins,1,0,bins};
            draws+=glitchDraws[algorithms[c]];
        }
        stream.Seed(skip(stream.state(),draws));
        if(!p.gate) algorithms[c]=stream.GetSample()&3;
    }
    busy=true;
}
float SpectralWork::level(unsigned i,unsigned plane) const {
    auto q=qualities[quality];
    unsigned index=i*q.banks;
    unsigned bank=index/512,bin=index%512*bins/512;
    float value=0;
    for(unsigned c=0;c<q.channels;++c)
        value=std::max(value,planes[plane].channel[c].magnitudes[bank][bin]);
    return std::min(1.f,std::log1p(value)/16.f);
}

SpectralWork::Worker SpectralWork::run() {
    using namespace stmlib;
    using namespace clouds;
    using std::copy; using std::fill;
    using T=float;
    constexpr int size_=bins,fft_size_=size;
    auto phasor=&oscillator;
    auto rng_=&random;
    auto fast_p2r=[](float magnitude,uint16_t angle,float* re,float* im) {
        *re=magnitude*lut_sin[(angle>>6)+256];
        *im=magnitude*lut_sin[angle>>6];
    };
    for(;;) {
        constexpr int quantum=144;
        int budget=quantum;
#define SLICE() do { if(--budget==0) { co_await std::suspend_always{}; budget=quantum; } } while(false)
        auto q=qualities[quality];
        int num_textures_=int(q.banks);
        auto& params=job.params;
        random.Seed(job.seed);
        auto next=active^1;
        for(unsigned c=0;c<q.channels;++c) {
            auto& old=planes[active].channel[c];
            auto& channel=planes[next].channel[c];
            auto& textures_=channel.magnitudes;
            auto phases_=channel.phase;
            auto phases_delta_=channel.delta;
            auto glitch_algorithm_=job.algorithms[c];
            for(unsigned bank=0;bank<q.banks;++bank) {
                SLICE();
                std::copy_n(old.magnitudes[bank],bins,textures_[bank]);
            }
            std::copy_n(old.phase,bins,phases_);
            std::copy_n(old.delta,bins,phases_delta_);
            float position=params.position,pitch_ratio=SemitonesToRatio(params.pitch);
            for(int j=0;j<size;++j) {
                SLICE();
                input[j]=lut_sine_window_4096[j]*analysis[c][(from+j)%ring];
            }
#include "SpectralLoops.inc"
            // A deferred restore uses the unused 4096 slots only as scratch.
            // Discard them before the new reader reaches its first analysis.
            if(restoreOnly) std::fill_n(analysis[c]+from,size,0);
            else for(int j=0;j<size;++j) {
                SLICE();
                auto& dst=synthesis[c][(from+j)%ring];
                int value=overlapContribution(output[j]*lut_sine_window_4096[j]/8192.f);
                dst=Clip16(value+(j<3072?dst:0));
            }
        }
        for(unsigned i=0;i<512;++i) {
            SLICE();
            planes[next].display[i]=level(i,next);
        }
#undef SLICE
        active=next;
        ++displayVersion;
        from=(from+1024)%ring;
        restoreOnly=busy=false;
        co_await std::suspend_always{};
    }
}

void Runtime::Impl::initSpectral() { spectrum.init(quality); }
void Runtime::Impl::spectral(clouds::Parameters& p) {
    auto q=qualities[quality];
    p.spectral.quantization=p.texture;
    p.spectral.refresh_rate=.01f+.99f*p.density;
    float warp=p.size-.5f;
    p.spectral.warp=4*warp*warp*warp+.5f;
    float r=p.density-.5f;
    r*=r*4.2f;
    p.spectral.phase_randomization=std::clamp(r-.05f,0.f,1.f);
    auto& w=spectrum;
    for(unsigned i=0;i<q.framesPerMs;++i) {
        auto j=w.head;
        w.analysis[0][j]=stmlib::Clip16(int(input[i].l*32768.f));
        output[i].l=w.synthesis[0][j]/16384.f;
        if(q.channels==2) {
            w.analysis[1][j]=stmlib::Clip16(int(input[i].r*32768.f));
            output[i].r=w.synthesis[1][j]/16384.f;
        } else output[i].r=output[i].l;
        w.head=(j+1)%w.ring;
    }
    hop+=q.framesPerMs;
    if(hop<1024) return;
    hop=0;
    // Even the longest stereo path must finish in the preceding 1024 slots.
    if(w.busy) std::terminate();
    w.begin(p,player.random);
}

uint64_t Runtime::spectrumDisplayVersion() const {return impl->spectrum.displayVersion;}
uint64_t Runtime::spectrumRevision() const {return impl->spectrum.revision;}
bool Runtime::spectrumPending() const {return impl->spectrum.busy;}
void Runtime::serviceSpectrum() noexcept {impl->spectrum.service();}
unsigned Runtime::mask() const {return impl->spectrum.mask;}
bool Runtime::saveSpectrum(std::byte* dest) const {
    static_assert(2*(2032*4*7+4096*2)+sizeof(SpectralWork::Pending)<=bankBytes);
    auto q=qualities[impl->quality];
    const auto& w=impl->spectrum;
    auto put=[&](const void* ptr,size_t bytes){std::memcpy(dest,ptr,bytes); dest+=bytes;};
    for(unsigned c=0;c<q.channels;++c) {
        auto& channel=w.planes[w.active].channel[c];
        put(channel.magnitudes,2032*q.banks*4);
        put(channel.phase,sizeof channel.phase);
        put(channel.delta,sizeof channel.delta);
    }
    if(w.busy) {
        put(&w.job,sizeof w.job);
        for(unsigned c=0;c<q.channels;++c) {
            auto n=std::min<unsigned>(w.ring-w.from,w.size);
            put(w.analysis[c]+w.from,n*2);
            put(w.analysis[c],(w.size-n)*2);
        }
    }
    return w.busy;
}
void Runtime::restoreSpectrum(const std::byte* source,unsigned mask,bool pending) {
    auto q=qualities[impl->quality];
    auto& w=impl->spectrum;
    auto get=[&](void* ptr,size_t bytes){std::memcpy(ptr,source,bytes); source+=bytes;};
    impl->mode=3;
    w.mask=mask;
    for(unsigned c=0;c<q.channels;++c) {
        auto& channel=w.planes[w.active].channel[c];
        get(channel.magnitudes,2032*q.banks*4);
        get(channel.phase,sizeof channel.phase);
        get(channel.delta,sizeof channel.delta);
    }
    for(unsigned i=0;i<512;++i) w.planes[w.active].display[i]=w.level(i,w.active);
    ++w.displayVersion;
    if(pending) {
        // Rebuild only the held state. Keep old synthesis and the temporary
        // analysis window out of the new reader's audio history.
        w.from=1024;
        get(&w.job,sizeof w.job);
        for(unsigned c=0;c<q.channels;++c) get(w.analysis[c]+w.from,w.size*2);
        w.busy=w.restoreOnly=true;
    }
}
void Runtime::resolveSpectrum(std::byte* data,unsigned quality,unsigned mask) {
    Runtime reader;
    reader.reset(1,quality);
    reader.restoreSpectrum(data,mask,true);
    while(reader.spectrumPending()) reader.serviceSpectrum();
    reader.saveSpectrum(data);
}
}
