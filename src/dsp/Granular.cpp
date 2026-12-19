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

namespace cumulus {
void Runtime::Impl::play(const RenderControls& s,const Presses& presses,bool frozen,bool gate,const Presses* grid) {
    auto& v=s.values;
    clouds::Parameters p{};
    p.position=v[0];
    p.size=v[1];
    p.pitch=v[2]*96.-48.;
    p.density=v[3];
    p.texture=v[4];
    p.stereo_spread=v[6];
    // Scatter left of center drifts the control itself, in every mode.
    // Centered or right of center draws nothing here.
    for(int i=0;i<3;++i) {
        float amount=float(.5-s.scatter[i])*2;
        if(amount<=0) continue;
        float walk=drift[i].next(player.random)*amount;
        if(i==0) p.position=std::clamp(p.position+walk,0.f,1.f);
        if(i==1) p.size=std::clamp(p.size+walk,0.f,1.f);
        if(i==2) p.pitch=std::clamp(p.pitch+walk*24,-48.f,48.f);
    }
    shiftSize=p.size;
    shiftPitch=p.pitch;
    unsigned count=0;
    for(auto n:presses) count+=n;
    timing.advance(s.mode,quality,count);
    p.trigger=count>0;
    p.gate=gate;
    p.freeze=frozen;
    if(s.mode==3) return spectral(p);
    if(s.mode==1) return stretch(p);
    if(s.mode==2) {
        // Synced delay times and loop lengths, unless Trigger taps set one.
        if(s.sync && !timing.tap) {
            auto q=qualities[quality];
            double longest=q.tapFrames();
            if(auto delay=noteFrames(p.position,bpm,q.framesPerMs*1000.,longest))
                p.position=float(delay/longest);
            if(auto loop=noteFrames(p.size,bpm,q.framesPerMs*1000.,longest))
                // Signed: notes shorter than Clouds' shortest free loop
                // (1% of the buffer) need a negative cube.
                p.size=float(std::cbrt((loop/longest-.01)/.99));
        }
        return loop(p);
    }
    p.granular.use_deterministic_seed=p.density<.5f;
    p.granular.overlap=std::max({0.f,.47f-p.density,p.density-.53f})*2.12f;
    p.granular.window_shape=p.texture<.75f?p.texture*1.333f:1.f;
    auto scatter=[&](int i) {return std::max(0.f,float(s.scatter[i]-.5)*2);};
    p.granular.position_scatter=scatter(0);
    p.granular.size_scatter=scatter(1);
    p.granular.pitch_scatter=scatter(2);
    // Envelope (parameter 119): left percussive, right reverse.
    p.granular.envelope_skew=float(std::clamp((s.envelope-.5)*2,-1.,1.));
    // With Sync, grid steps replace automatic onsets. Right of center each
    // step fires by chance; Trigger presses still add grains.
    Presses merged;
    const Presses* starts=&presses;
    if(s.sync) {
        p.granular.clocked=true;
        merged=presses;
        if(grid) {
            double chance=gridChance(v[3]);
            for(int i=0;i<32;++i)
                for(int n=0;n<(*grid)[i];++n)
                    if(chance>=1 || (chance>0 && player.random.GetFloat()<chance))
                        merged[i]=uint8_t(std::min(255,merged[i]+1));
        }
        starts=&merged;
    }
    if(qualities[quality].reduced()) {
        Presses reduced{};
        for(int i=0;i<16;++i)
            reduced[i]=uint8_t(std::min(255,(*starts)[2*i]+(*starts)[2*i+1]));
        player.Play(compact,p,&output[0].l,16,reduced.data(),started,dropped);
    } else player.Play(ring,p,&output[0].l,32,starts->data(),started,dropped);
}
}
