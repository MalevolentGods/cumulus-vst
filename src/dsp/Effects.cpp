// Copyright 2014 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// 
// See http://creativecommons.org/licenses/MIT/ for more information.
//
#include "Clouds.h"
#include "stmlib/dsp/parameter_interpolator.h"

namespace cumulus {
using namespace stmlib;
void Runtime::Impl::inject(const RenderControls& s,bool frozen) {
    float amount=s.values[7],character=float(s.tape),boost=float(s.boost);
    freezeLevel+=.0005f*((frozen?1.f:0.f)-freezeLevel);
    float cutoff=(20.f+100.f*amount*amount)/(qualities[quality].framesPerMs*1000.f);
    filter[0].set_f_q<FREQUENCY_FAST>(cutoff,1.f);
    filter[1].set(filter[0]);
    filter[0].Process<FILTER_MODE_HIGH_PASS>(&feedback[0].l,&feedback[0].l,32,2);
    filter[1].Process<FILTER_MODE_HIGH_PASS>(&feedback[0].r,&feedback[0].r,32,2);
    float gain=amount*(1.f-freezeLevel);
    if(!(boost>0.f)) loopLimit.reset();
    if(character>0.f || boost>0.f) {
        // Tape saturates the loop; Feedback boost drives it past unity, up to
        // three times, held by a limiter and a hard-bounded soft clip.
        float drive=1.f+2.f*boost;
        for(int i=0;i<32;++i) {
            auto& x=input[i];
            float l=saturate(drive*feedback[i].l,character),r=saturate(drive*feedback[i].r,character);
            if(boost>0.f) {
                float g=loopLimit.gain(l,r);
                l=SoftClip(gain*1.4f*g*l+x.l);
                r=SoftClip(gain*1.4f*g*r+x.r);
            } else {
                l=SoftLimit(gain*1.4f*l+x.l);
                r=SoftLimit(gain*1.4f*r+x.r);
            }
            x.l+=gain*(l-x.l);
            x.r+=gain*(r-x.r);
        }
        return;
    }
    for(int i=0;i<32;++i) {
        auto& x=input[i];
        x.l+=gain*(SoftLimit(gain*1.4f*feedback[i].l+x.l)-x.l);
        x.r+=gain*(SoftLimit(gain*1.4f*feedback[i].r+x.r)-x.r);
    }
}
void Runtime::Impl::effects(const RenderControls& s,bool frozen) {
    float texture=s.values[4],send=s.values[7],spaceMix=s.values[8];
    if(s.mode!=3) {
        diffuser.set_amount(s.mode==0?std::max(0.f,(texture-.75f)*4.f):float(s.values[3]));
        diffuser.Process(output,32);
    }
    if(s.mode==2 && (!frozen || timing.tap)) {
        // The dials as play() left them, drift included.
        shifter.set_ratio(SemitonesToRatio(shiftPitch));
        shifter.set_size(shiftSize);
        shifter.Process(output,32);
    }
    if(s.mode==1 || s.mode==2) {
        float low=std::min(.499f,.5f*SemitonesToRatio(std::min(texture-.5f,0.f)*216.f));
        float high=.25f*SemitonesToRatio(std::max(-.5f,texture-1.f)*216.f);
        lp[0].set_f_q<FREQUENCY_FAST>(low,1.f+3.f*(1.f-send)*(.5f-low));
        hp[0].set_f_q<FREQUENCY_FAST>(high,1.f);
        lp[1].set(lp[0]); hp[1].set(hp[0]);
        for(int c=0;c<2;++c) {
            auto* channel=c?&output[0].r:&output[0].l;
            lp[c].Process<FILTER_MODE_LOW_PASS>(channel,channel,32,2);
            hp[c].Process<FILTER_MODE_HIGH_PASS>(channel,channel,32,2);
        }
    }
    tape.process(output,32,float(s.tape));
    std::copy_n(output,32,feedback);
    float amount=std::clamp(spaceMix*.95f+send*(2.f-send)*freezeLevel,0.f,1.f);
    reverb.set_amount(amount*.54f);
    reverb.set_diffusion(.7f);
    reverb.set_time(.35f+.63f*amount);
    reverb.set_input_gain(.2f);
    reverb.set_lp(.6f+.37f*send);
    if(s.boost>0) reverbLimit.process(output,32);
    else reverbLimit.reset();
    reverb.Process(output,32);
}
void Runtime::render(const Pcm* in,Pcm* out,Frame* wet,const RenderControls& s,bool frozen,
                     const Presses& presses,bool gate,bool externalClock,const Presses* grid) noexcept {
    if(impl->quality!=s.quality) reset(impl->player.random.state(),s.quality);
    auto q=qualities[s.quality];
    auto& r=*impl;
    for(int i=0;i<32;++i) r.input[i]={in[i].l/32768.f,in[i].r/32768.f};
    if(q.channels==1) for(auto& v:r.input) v.l=v.r=(v.l+v.r)*.5f;
    r.inject(s,frozen);
    clouds::FloatFrame tmp[32];
    if(q.reduced()) {
        r.down.Process(r.input,tmp,32);
        std::copy_n(tmp,16,r.input);
    }
    r.mode=s.mode;
    if(s.mode!=3) r.record(frozen);
    // Direct core renders have no host sample clock.
    if(s.mode==3 && !externalClock)
        for(unsigned i=0;i<32 && r.spectrum.busy;++i) r.spectrum.service();
    r.play(s,presses,frozen,gate,grid);
    if(q.reduced()) {
        r.up.Process(r.output,tmp,16);
        std::copy_n(tmp,32,r.output);
    }
    r.effects(s,frozen);
    ParameterInterpolator blend(&r.blend,float(s.values[5]),size_t(32));
    for(int i=0;i<32;++i) {
        wet[i]={r.output[i].l,r.output[i].r};
        float value=std::clamp(blend.Next(),0.f,1.f);
        if(out) {
            out[i].l=int16_t(mix(in[i].l/32768.f,wet[i].l,value)*32768.f);
            out[i].r=int16_t(mix(in[i].r/32768.f,wet[i].r,value)*32768.f);
        }
    }
}
}
