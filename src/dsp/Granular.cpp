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
void Runtime::Impl::play(const RenderControls& s,const Presses& presses,bool frozen,bool gate) {
    auto& v=s.values;
    clouds::Parameters p{};
    p.position=v[0];
    p.size=v[1];
    p.pitch=v[2]*96.-48.;
    p.density=v[3];
    p.texture=v[4];
    p.stereo_spread=v[6];
    unsigned count=0;
    for(auto n:presses) count+=n;
    timing.advance(s.mode,quality,count);
    p.trigger=count>0;
    p.gate=gate;
    p.freeze=frozen;
    if(s.mode==3) return spectral(p);
    if(s.mode==1) return stretch(p);
    if(s.mode==2) return loop(p);
    p.granular.use_deterministic_seed=p.density<.5f;
    p.granular.overlap=std::max({0.f,.47f-p.density,p.density-.53f})*2.12f;
    p.granular.window_shape=p.texture<.75f?p.texture*1.333f:1.f;
    if(qualities[quality].reduced()) {
        Presses reduced{};
        for(int i=0;i<16;++i)
            reduced[i]=uint8_t(std::min(255,presses[2*i]+presses[2*i+1]));
        player.Play(compact,p,&output[0].l,16,reduced.data(),started,dropped);
    } else player.Play(ring,p,&output[0].l,32,presses.data(),started,dropped);
}
}
