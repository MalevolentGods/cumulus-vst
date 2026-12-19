#include "engine/Runtime.h"
#include "engine/Quality.h"
#include <algorithm>
#include <vector>
#include <stdexcept>
using namespace cumulus;
int main() {
    // Every quality must fit both channels in one exchange bank.
    for(auto q:qualities) if(q.channels*q.channelBytes()>bankBytes) return 13;
    for(unsigned i=0;i<4;++i) {
        auto q=qualities[i];
        Runtime a,b;
        Sound s;
        s.quality=i;
        s.values[3]=.5;
        Pcm in[32]{};
        Frame out[32]{};
        for(auto& x:in) x={25000,11000};
        for(unsigned n=0;n<q.capacity/q.framesPerMs+3;++n) {
            a.render(in,nullptr,out,s,false,{});
            unsigned frames=(n+1)*q.framesPerMs;
            if(a.valid()!=std::min(frames,q.capacity) || a.head()!=frames%q.capacity) return 8;
        }
        std::vector<std::byte> raw(bankBytes),copy(raw.size());
        a.saveCapture(raw.data());
        b.reset(1,i);
        if(!b.restoreCapture(raw,a.head(),a.valid()) || !a.guardsValid() || !b.guardsValid()) return 9;
        b.saveCapture(copy.data());
        if(raw!=copy || raw[q.channelBytes()-1]==std::byte{}) return 10;
        auto start=a.head();
        Presses burst{};
        burst[0]=q.grains+3;
        a.render(in,nullptr,out,s,true,burst);
        if(a.head()!=start || a.starts()!=q.grains || a.drops()!=3) return 11;
        for(int n=0;n<1200;++n) a.render(in,nullptr,out,s,true,{});
        a.render(in,nullptr,out,s,true,burst);
        if(a.starts()!=2*q.grains || a.drops()!=6) return 12;
    }

    for(int blocks:{0,1,1021,1022,2044}) {
        Runtime live,restored;
        Pcm input[32]{};
        Frame a[32],b[32];
        Sound s;
        s.values[3]=.5;
        for(int i=0;i<blocks;++i) {
            for(int j=0;j<32;++j) input[j]={int16_t(i+j+1),int16_t(-1-i-j)};
            live.render(input,nullptr,a,s,false,{});
        }
        std::vector<std::byte> raw(bankBytes),copy(raw.size());
        live.saveCapture(raw.data());
        if(live.head()!=blocks*32%32696 || live.valid()!=std::min(32696,blocks*32)) return 1;
        if(!restored.restoreCapture(raw,live.head(),live.valid())) return 2;
        restored.saveCapture(copy.data());
        if(raw!=copy || live.head()!=restored.head() || live.valid()!=restored.valid()) return 3;
        if(restored.restoreCapture(raw,32696,32) || restored.restoreCapture(raw,0,32697)) return 4;
        if(blocks<1022 && std::any_of(raw.begin()+blocks*64,raw.begin()+65392,
            [](auto v){return v!=std::byte{};})) return 5;
        if(!restored.guardsValid() || !live.guardsValid()) return 6;
        raw.pop_back();
        if(restored.restoreCapture(raw,0,0)) return 7;
    }
}
