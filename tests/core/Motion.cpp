// Tempo sync and per-grain randomness (BEADS_UPDATE.md, items 1 and 2).
#include "engine/Motion.h"
#include "engine/Runtime.h"
#include <array>
#include "engine/Display.h"
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>
using namespace cumulus;
#define CHECK(x) do {if(!(x)) {std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::exit(1);}} while(false)

namespace {
struct Lcg {
    uint32_t state;
    float GetFloat() {state=state*1664525u+1013904223u; return state/4294967296.f;}
};
std::vector<long> ticks(BeatGrid& grid,const Transport& t,int rate,int frames,double step,long base=0) {
    std::vector<long> out;
    grid.begin(t,rate);
    for(int i=0;i<frames;++i) if(grid.next(step)) out.push_back(base+i);
    return out;
}

void grid() {
    // Density picks the step: slowest near the center, 1/32 at the far left,
    // a 1/16 grid with rising chance right of center, nothing at the center.
    CHECK(gridStep(.5)==0 && gridChance(.5)==0);
    CHECK(gridStep(.46)==4 && gridStep(0)==1/8.);
    CHECK(gridStep(.47*(1-3.5/8))==1/2.);
    CHECK(gridStep(.54)==1/4. && gridStep(1)==1/4.);
    CHECK(gridChance(1)==1 && std::abs(gridChance(.765)-.5)<1e-9 && gridChance(.2)==1);
    double last=99;
    for(double d=0;d<.47;d+=.001) {CHECK(gridStep(d)<=last || gridStep(d)>=last); }
    for(double d=.001;d<.47;d+=.001) CHECK(gridStep(d)>=gridStep(d-.001));

    // Playing at 120 BPM and 48 kHz: quarter notes are 24000 frames apart and
    // land on the host's beat positions, across callback boundaries.
    BeatGrid g;
    Transport t{120,0,true,true,true};
    std::vector<long> all;
    for(int block=0;block<200;++block) {
        t.beats=block*512/24000.;
        auto some=ticks(g,t,48000,512,1,block*512L);
        all.insert(all.end(),some.begin(),some.end());
    }
    CHECK((all==std::vector<long>{0,24000,48000,72000,96000}));

    // Starting mid-beat waits for the next step; tiny backward rounding by
    // the host never repeats a step.
    g.reset();
    t.beats=.5;
    CHECK((ticks(g,t,48000,12001,1)==std::vector<long>{12000}));
    t.beats=g.position()-1e-6;
    CHECK(ticks(g,t,48000,10,1).empty());

    // A loop back to an earlier bar fires its first step at once.
    g.reset();
    t.beats=3.75;
    CHECK((ticks(g,t,48000,6001,1)==std::vector<long>{6000}));
    t.beats=0;
    CHECK((ticks(g,t,48000,2,1)==std::vector<long>{0}));

    // A jump to the middle of a step waits for the next one, forward or
    // back; a jump onto a step line fires it.
    for(double to:{.5,6.5}) {
        g.reset();
        t.beats=3.75;
        CHECK((ticks(g,t,48000,6001,1)==std::vector<long>{6000}));
        t.beats=to;
        CHECK((ticks(g,t,48000,12001,1)==std::vector<long>{12000}));
    }
    g.reset();
    t.beats=3.75;
    ticks(g,t,48000,6001,1);
    t.beats=2;
    CHECK((ticks(g,t,48000,2,1)==std::vector<long>{0}));

    // Stopped: free-runs at the tempo from where it was.
    g.reset();
    Transport stopped{90,123.4,true,true,false};
    auto free=ticks(g,stopped,44100,44100*2,1/4.);
    CHECK(free.size()==12 && free[0]==0);
    for(size_t i=1;i<free.size();++i) CHECK(std::abs(free[i]-free[i-1]-7350)<=1);

    // No tempo from the host: 120 BPM.
    g.reset();
    CHECK(ticks(g,Transport{0,0,false,false,false},48000,48000,1).size()==2);
    g.reset();
    CHECK(ticks(g,Transport{NAN,NAN,true,true,true},48000,48000,1).size()==2);
}

void notes() {
    // 120 BPM at the 32 kHz core: a quarter is 16000 frames. Values longer
    // than the buffer are left out, so the top of the dial is the longest fit.
    CHECK(noteFrames(0,120,32000,32632)==2000);
    CHECK(noteFrames(1,120,32000,32632)==32000);
    CHECK(noteFrames(1,120,32000,31000)==16000*4/3.);
    CHECK(noteFrames(.6,120,32000,1e9)==16000 && noteFrames(.5,120,32000,1e9)==16000*2/3.);
    CHECK(noteFrames(1,20,16000,100)==0);
}

void drift() {
    Lcg random{42};
    Drift d;
    float low=0,high=0,step=0,previous=0;
    for(int i=0;i<60000;++i) {
        float v=d.next(random);
        CHECK(v>=-.5f && v<=.5f);
        low=std::min(low,v); high=std::max(high,v);
        step=std::max(step,std::abs(v-previous));
        previous=v;
    }
    // Wanders over most of the range, smoothly, from zero.
    CHECK(high-low>.4f && step<1e-3f);
    Lcg again{42};
    Drift e;
    for(int i=0;i<60000;++i) e.next(again);
    CHECK(e.value()==d.value() && again.state==random.state);
}

// Runtime: grains with Sync on start only on grid steps.
struct Rig {
    Runtime r;
    Sound s;
    Pcm in[32]{};
    Frame wet[32]{};
    explicit Rig(uint32_t seed):r(seed) {
        s.values[5]=1;
        for(int i=0;i<32;++i) in[i]={int16_t(8000*std::sin(i*.3)),int16_t(-6000*std::sin(i*.2))};
        for(int i=0;i<1100;++i) r.render(in,nullptr,wet,s,false,{});
    }
    void run(int n,bool frozen,const Presses& grid={}) {
        for(int i=0;i<n;++i) r.render(in,nullptr,wet,s,frozen,{},false,false,&grid);
    }
};

void syncedGrains() {
    Rig a(7);
    a.s.sync=true;
    a.s.values[3]=.05; // far left: would be dense regular grains without Sync
    auto before=a.r.starts();
    a.run(2000,true);
    CHECK(a.r.starts()==before);
    Presses grid{};
    grid[5]=1;
    a.run(1,true,grid);
    CHECK(a.r.starts()==before+1);
    // Right of center each step starts a grain by chance.
    a.s.values[3]=.765;
    before=a.r.starts();
    for(int i=0;i<400;++i) a.run(1,true,grid), a.run(20,true);
    auto started=a.r.starts()-before;
    CHECK(started>150 && started<250);
    a.s.values[3]=1;
    before=a.r.starts();
    for(int i=0;i<100;++i) a.run(1,true,grid), a.run(20,true);
    CHECK(a.r.starts()-before==100);
    // Without Sync the grid is ignored and Density runs freely.
    a.s.sync=false;
    a.s.values[3]=.5;
    before=a.r.starts();
    a.run(50,true,grid);
    CHECK(a.r.starts()==before);
}

void syncedLoop() {
    // Looping Delay with Sync: Size picks the loop length in note values.
    Rig a(3);
    a.s.mode=2;
    a.r.changeMode(2);
    a.s.sync=true;
    a.r.tempo(120);
    a.s.values[1]=.7;
    a.run(2000,false);
    a.run(3000,true);
    Display d;
    d.mode=2;
    d.frozen=true;
    a.r.describe(d);
    // 1/4 at 120 BPM is 16000 core frames, 500 ms.
    CHECK(std::abs(d.duration-500)<1);
    // Position picks the delay time the same way: 1/8 is 250 ms.
    a.s.values[0]=.45;
    a.run(6000,false);
    d.frozen=false;
    a.r.describe(d);
    CHECK(std::abs(d.duration-250)<2);
}

void clockedOnly() {
    // With Sync, a grid step starts exactly one grain even when Size and
    // Density would make Clouds' regular onsets very fast, at every quality.
    for(uint8_t quality=0;quality<4;++quality) {
    Rig a(7);
    a.s.quality=quality;
    a.s.sync=true;
    a.s.values[1]=0;
    a.s.values[3]=0;
    a.run(200,true);
    for(int k=0;k<50;++k) {
        auto before=a.r.starts();
        Presses grid{};
        grid[0]=1;
        a.run(1,true,grid);
        a.run(10,true);
        CHECK(a.r.starts()==before+1);
    }
    }
}

void shortLoop() {
    // A synced 1/32 loop shorter than Clouds' shortest free loop keeps its
    // length: 62.5 ms at 120 BPM, reduced mono quality.
    Rig a(3);
    a.s.quality=3;
    a.s.mode=2;
    a.r.changeMode(2);
    a.s.sync=true;
    a.r.tempo(120);
    a.s.values[1]=0;
    a.run(4000,false);
    a.run(3000,true);
    Display d;
    d.mode=2;
    d.frozen=true;
    a.r.describe(d);
    std::printf("1/32 loop %.2f ms capacity %u\n",d.duration,d.capacity);
    CHECK(std::abs(d.duration-62.5)<1);
}

void liveDrift() {
    // Size and Pitch drift reach the live Looping Delay's pitch shifter, as
    // the dials themselves do.
    auto render=[](std::array<double,3> amounts) {
        Rig c(21);
        c.s.mode=2;
        c.r.changeMode(2);
        c.s.values[1]=.6;
        c.s.values[2]=.6;
        c.s.scatter=amounts;
        std::vector<float> out;
        for(int i=0;i<6000;++i) {
            c.run(1,false);
            for(auto v:c.wet) out.push_back(v.l);
        }
        return out;
    };
    auto plain=render({.5,.5,.5});
    CHECK(render({.5,0,.5})!=plain);
    CHECK(render({.5,.5,0})!=plain);
}

void scatter() {
    // Centered scatter draws nothing: same random sequence and output as
    // before the controls existed.
    Rig a(11),b(11);
    a.s.values[3]=b.s.values[3]=.2;
    b.s.scatter={.5,.5,.5};
    for(int i=0;i<3000;++i) {
        a.r.render(a.in,nullptr,a.wet,a.s,true,{});
        b.r.render(b.in,nullptr,b.wet,b.s,true,{});
    }
    CHECK(a.r.randomState()==b.r.randomState());

    // Position scatter spreads grains through the buffer.
    auto spread=[](double amount) {
        Rig c(5);
        c.s.values[0]=0;
        c.s.values[1]=.1;
        c.s.values[3]=.1;
        c.s.scatter[0]=amount;
        float low=1,high=0;
        for(int i=0;i<4000;++i) {
            c.run(1,true);
            Display d;
            c.r.describe(d);
            for(unsigned v=0;v<d.count;++v) {low=std::min(low,d.voices[v]); high=std::max(high,d.voices[v]);}
        }
        return high-low;
    };
    auto still=spread(.5),scattered=spread(1);
    CHECK(still<.35f && scattered>.8f);

    // Pitch and Size scatter change the sound and stay finite. Reproducible.
    auto render=[](std::array<double,3> amounts,uint32_t seed) {
        Rig c(seed);
        c.s.values[3]=.15;
        c.s.scatter=amounts;
        double sum=0;
        for(int i=0;i<3000;++i) {
            c.run(1,true);
            for(auto v:c.wet) {CHECK(std::isfinite(v.l) && std::isfinite(v.r)); sum+=v.l*v.l+v.r*v.r;}
        }
        return sum;
    };
    auto plain=render({.5,.5,.5},9);
    for(auto amounts:{std::array<double,3>{.5,1,.5},{.5,.5,1},{0,0,0},{1,1,1}}) {
        auto x=render(amounts,9);
        CHECK(x!=plain && x>0 && x==render(amounts,9));
    }
}

void drifting() {
    // Left of center the control wanders slowly, in every mode.
    for(unsigned mode:{0u,1u,2u}) {
        Rig c(13);
        c.s.mode=uint8_t(mode);
        c.r.changeMode(mode);
        c.s.values[0]=.5;
        c.s.values[3]=.1;
        c.s.scatter[0]=0;
        c.run(1000,false);
        float low=1,high=0;
        for(int i=0;i<12000;++i) {
            c.run(1,mode==0);
            Display d;
            d.mode=uint8_t(mode);
            c.r.describe(d);
            float where=d.start;
            if(mode==0) {
                if(!d.count) continue;
                where=0;
                for(unsigned v=0;v<d.count;++v) where+=d.voices[v]/d.count;
            }
            low=std::min(low,where); high=std::max(high,where);
        }
        CHECK(high-low>.15f);
    }
}
}

int main() {
    grid();
    notes();
    drift();
    syncedGrains();
    syncedLoop();
    shortLoop();
    clockedOnly();
    liveDrift();
    scatter();
    drifting();
    std::puts("motion ok");
}
