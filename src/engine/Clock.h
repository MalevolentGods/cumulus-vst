#pragma once
#include "Runtime.h"
#include <algorithm>
#include <cmath>
#include <vector>
namespace cumulus {
class Clock {
    struct Filter {
        std::vector<std::array<float,64>> taps;
        std::array<Frame,128> history{};
        unsigned cursor=0,phase=0,step=0,limit=0;
        void setup(int,int,bool);
        void clear() {history={}; cursor=phase=0;}
        void store(Frame v) {
            cursor=(cursor+63)%64;
            history[cursor]=history[cursor+64]=v;
        }
        Frame read() const {
            Frame y{};
            auto& row=taps[phase];
            for(unsigned j=0;j<64;++j) {
                y.l+=history[cursor+j].l*row[j];
                y.r+=history[cursor+j].r*row[j];
            }
            return y;
        }
    } down,up;
    std::array<Pcm,32> in{};
    std::array<Frame,32> wet{};
    unsigned index=0,extra=0;
    static int16_t pcm(float v) {
        return int16_t(std::clamp(v*32768.f,-32768.f,32767.f));
    }
public:
    void setup(int);
    void clear();
    int padding() const {return extra;}
    unsigned offset() const {return index;}
    bool coreTick() const {return down.phase+down.step>=down.limit;}
    template<class Render> Frame step(Frame f,Render render) {
        Frame y=up.read();
        up.phase=(up.phase+up.limit)%up.step;
        down.store(f);
        down.phase+=down.step;
        if(down.phase>=down.limit) {
            down.phase-=down.limit;
            auto v=down.read();
            in[index]={pcm(v.l),pcm(v.r)};
            if(++index==32) {
                render(in.data(),wet.data());
                index=0;
            }
            up.store(wet[index]);
        }
        return y;
    }
};
}
