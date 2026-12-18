#include "engine/Clock.h"
#include <cmath>
#include <iostream>
using namespace cumulus;
int main() {
    for(int rate:{44100,48000,96000}) {
        Clock clock;
        clock.setup(rate);
        double max=0,energy=0;
        int peak=-1,count=0;
        for(int i=0;i<rate;++i) {
            float v=i==0?.5f:i>rate/2?.1f*std::sin(3.141592653589793*(.89*i+.05*i*i/double(rate))):0;
            auto result=clock.step({v,v},[&](const Pcm* source, Frame* dest) {
                ++count;
                for(int j=0;j<32;++j) dest[j]={source[j].l/32768.f,source[j].r/32768.f};
            });
            if(!std::isfinite(result.l) || result.l!=result.r) return 1;
            if(std::abs(result.l)>max) {peak=i; max=std::abs(result.l);}
            if(i>rate*.6) energy+=result.l*result.l;
        }
        std::cout<<rate<<" peak "<<peak<<" gain "<<max<<" stopband "<<energy/rate<<std::endl;
        if(count!=1000 || std::abs(peak+clock.padding()-std::round(.004*rate))>1 ||
           clock.padding()<=4 || max<.1 || max>.51 || energy/rate>1e-7) return 2;
    }
}
