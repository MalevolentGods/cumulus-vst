#include "Display.h"
#include "dsp/Clouds.h"
#include <cmath>
#include <bit>

namespace cumulus {
void Runtime::Impl::updatePeak(unsigned i) {
    auto q=qualities[quality];
    unsigned bin=i*512/q.capacity;
    int peak=0;
    for(unsigned c=0;c<q.channels;++c) {
        int sample=q.reduced()?clouds::MuLaw2Lin(encoded[c][i]):storage[c][i];
        peak=std::max(peak,std::abs(sample));
    }
    float v=peak/32768.f;
    peaks[bin]=(!i || (i-1)*512/q.capacity!=bin)?v:std::max(v,peaks[bin]);
}
Region region(double position,double size,double pitch,unsigned quality) {
    auto q=qualities[quality];
    float semitones=pitch*96-48;
    float speed=stmlib::SemitonesToRatio(semitones);
    float frames=stmlib::Interpolate(clouds::lut_grain_size,size,256);
    if(speed>1) frames=std::min(frames,q.capacity*.25f*stmlib::SemitonesToRatio(-semitones));
    float width=frames*speed/q.capacity;
    float travel=1-width-frames/q.capacity;
    return {1-width-float(position)*travel,width,float(int(frames)&~1)/q.framesPerMs,travel};
}
void Runtime::describe(Display& d,bool reuseBins) {
    if(d.mode==3) {
        auto& work=impl->spectrum;
        d.mask=work.mask;
        d.capacity=qualities[impl->quality].banks;
        d.valid=std::popcount(d.mask);
        d.count=0;
        d.width=1.f/d.capacity;
        d.start=float(d.values[0])*(1.f-d.width);
        d.duration=0;
        if(!reuseBins) d.bins=work.planes[work.active].display;
        return;
    }
    d.capacity=qualities[impl->quality].capacity;
    d.head=head(); d.valid=valid();
    d.count=impl->player.markers(d.voices.data(),d.head,d.capacity);
    auto r=region(d.values[0],d.values[1],d.values[2],impl->quality);
    d.start=r.start; d.width=r.width; d.duration=r.duration;
    d.tap=impl->timing.tap;
    d.sweep=impl->timing.sweep;
    auto q=qualities[impl->quality];
    if(d.mode==1) {
        d.width=float(impl->stretcher.windowSize())/q.capacity;
        d.start=(1.f-impl->stretcher.position())*(1.f-d.width);
        d.duration=d.width*q.capacity/q.framesPerMs;
        d.count=0;
    } else if(d.mode==2) {
        auto& loop=impl->looper;
        float length=d.frozen?loop.duration():loop.delay();
        d.width=length/q.capacity;
        d.start=1.f-d.width-(d.frozen?loop.point()/q.capacity:0.f);
        d.duration=length/q.framesPerMs;
        d.count=1;
        d.voices[0]=d.start+(d.frozen?loop.phase()/q.capacity:0.f);
    }
    auto first=d.head*512/d.capacity;
    for(unsigned i=0;i<512;++i) d.bins[i]=impl->peaks[(i+first)%512];
}
Display Displays::read() {
    for(;;) {
        auto i=current.load();
        auto& slot=slots[i];
        auto count=slot.pins.load();
        if(count==~0u || !slot.pins.compare_exchange_strong(count,count+1)) continue;
        auto copy=slot.data;
        --slot.pins;
        return copy;
    }
}
}
