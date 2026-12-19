#include "dsp/Clouds.h"

namespace cumulus {
Runtime::Runtime(uint32_t seed):impl(std::make_unique<Impl>()) {impl->initialize(seed);}
Runtime::~Runtime()=default;
void Runtime::reset(uint32_t seed,unsigned quality) noexcept {
    // Value initialization also clears upstream state normally in static RAM.
    auto nextDisplay=impl->spectrum.displayVersion+1;
    auto bpm=impl->bpm;
    std::destroy_at(impl.get());
    std::construct_at(impl.get());
    impl->spectrum.displayVersion=nextDisplay;
    impl->bpm=bpm;
    impl->quality=quality;
    impl->initialize(seed);
}
void Runtime::Impl::initialize(uint32_t seed) {
    auto q=qualities[quality];
    shifter.Init(pitchMemory);
    search.Init(correlation,correlation+130);
    stretcher.Init(&search,q.channels);
    looper.Init(q.channels);
    down.Init();
    up.Init();
    player.Init(q.channels,q.grains);
    player.random.Seed(seed);
    initSpectral();
    for(int c=0;c<2;++c) {
        if(q.reduced()) compact[c].Init(encoded[c],q.capacity+8,tail[c]);
        else ring[c].Init(storage[c],q.capacity+8,tail[c]);
        filter[c].Init(); lp[c].Init(); hp[c].Init();
    }
    diffuser.Init(diffusion);
    reverb.Init(space);
    tape.init(seed);
}
void Runtime::changeMode(unsigned mode) {
    if(mode==impl->mode) return;
    auto q=qualities[impl->quality];
    impl->mode=mode;
    for(unsigned c=0;c<2;++c) {
        impl->filter[c].Init(); impl->lp[c].Init(); impl->hp[c].Init();
    }
    impl->shifter.Clear();
    impl->player.Init(q.channels,q.grains);
    impl->search.Init(impl->correlation,impl->correlation+130);
    impl->stretcher.Init(&impl->search,q.channels);
    impl->looper.Init(q.channels);
}
void Runtime::tempo(double bpm) noexcept {impl->bpm=bpm;}
Timing Runtime::timing() const {return impl->timing;}
void Runtime::restoreTiming(unsigned tap,unsigned sweep) {impl->timing.restore(tap,sweep);}
uint32_t Runtime::randomState() const {return impl->player.random.state();}
uint64_t Runtime::starts() const {return impl->started;}
uint64_t Runtime::drops() const {return impl->dropped;}
unsigned Runtime::head() const {return impl->quality>=2?impl->compact[0].head():impl->ring[0].head();}
unsigned Runtime::valid() const {return impl->extent;}
}
