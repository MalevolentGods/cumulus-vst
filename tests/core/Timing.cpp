#include <initializer_list>
#include "engine/Timing.h"
#include <stdexcept>
using namespace cumulus;
#define VERIFY(v) do{if(!(v)) throw std::runtime_error(#v);}while(false)
namespace { void clocked(); void repeats(); }
int main() {
    clocked();
    repeats();
    unsigned expiry[]={32632,59320,65336,118712};
    for(unsigned q=0;q<4;++q) {
        unsigned step=q<2?32:16;
        Timing t;
        t.advance(2,q,1);
        for(int i=1;i<250;++i) t.advance(2,q,0);
        t.advance(2,q,1);
        VERIFY(t.tap==250*step);
        auto saved=t.tap;
        for(bool restored:{false,true}) {
            if(restored) t.restore(saved,0);
            unsigned elapsed=0;
            while(elapsed+step<expiry[q]) {
                t.advance(elapsed<16000?1:2,q,0);
                elapsed+=step;
                VERIFY(t.tap==saved);
            }
            t.advance(2,q,0);
            VERIFY(!t.tap);
        }
        t={};
        for(int interval:{250,500}) {
            for(int i=1;i<interval;++i) t.advance(1,q,0);
            t.advance(1,q,1);
            VERIFY(t.sweep==interval);
        }
        t.advance(1,q,3);
        VERIFY(t.sweep==10);
        t.advance(3,q,0);
        VERIFY(!t.tap && !t.sweep);
    }
}
#include "engine/Engine.h"
#include "engine/Quality.h"
#include <memory>
namespace {
void clocked() {
    for(unsigned i=0;i<4;++i) {
        auto pool=std::make_unique<Exchange>();
        Session s;
        Engine engine;
        engine.setup(48000);
        engine.scheduler.begin(48);
        s.active.quality=i; s.active.mode=2;
        auto run=[&](unsigned ms) {
            while(ms--) for(int j=0;j<48;++j) engine.process({.08f,-.12f},s);
            engine.syncTiming(s);
        };
        auto q=qualities[i];
        engine.scheduler.presses=1;
        run(250);
        engine.scheduler.presses=1;
        run(1);
        engine.scheduler.frozen=true;
        engine.hold(s,*pool);
        VERIFY(s.active.held && s.active.held->tap==250*q.framesPerMs);
        engine.command(Command::Mark,s,*pool);
        for(int k=0;k<3;++k) {
            if(k==1) engine.command(Command::Recall,s,*pool);
            if(k==2) {
                s.active=*s.point;
                engine.restore(s.active,*pool);
            }
            engine.scheduler.begin(48);
            s.bypass=true;
            run(8000);
            VERIFY(s.active.held->tap==250*q.framesPerMs);
            s.bypass=false;
            s.active.mode=1;
            run(100);
            s.active.mode=2;
            run(q.tapFrames()/q.framesPerMs-100);
            VERIFY(s.active.held->tap==250*q.framesPerMs);
            run(1);
            VERIFY(!s.active.held->tap && s.point->held->tap==250*q.framesPerMs);
        }
    }
}
}

#include "engine/StateCodec.h"
#include <vector>
#include <cmath>
#include <cstdio>
namespace {
void repeats() {
    for(unsigned quality=0;quality<4;++quality) for(bool pause:{false,true}) {
        auto pool=std::make_unique<Exchange>();
        Engine e;
        Session s;
        auto q=qualities[quality];
        s.active.quality=quality;
        s.active.mode=2;
        s.active.values={0,.4,.5,0,.5,1,0,0,0};
        e.setup(48000);
        e.restore(s.active,*pool);
        e.scheduler.begin(48);
        std::vector<float> audio;
        auto tick=[&](float input=0.f) {
            float peak=0;
            for(int i=0;i<48;++i) {
                auto frame=e.process({input,input},s);
                audio.push_back(frame.l); audio.push_back(frame.r);
                peak=std::max(peak,std::abs(frame.l));
            }
            e.syncTiming(s);
            return peak;
        };
        for(int i=0;i<250;++i) {
            if(!i) e.scheduler.presses=1;
            tick(i==80?.35f:0.f);
        }
        e.scheduler.presses=1;
        e.scheduler.frozen=true;
        e.hold(s,*pool);
        tick();
        e.command(Command::Mark,s,*pool);
        auto project=encodeState(s,*pool);
        std::vector<float> clean;
        for(int path=0;path<3;++path) {
            if(path) {
                // Inject a separate marker into the live effects immediately
                // before restoring the marked capture on a clean reader.
                e.scheduler.frozen=false;
                e.hold(s,*pool);
                s.active.values[8]=1;
                for(int i=0;i<100;++i) tick(i%5==0?.8f:0.f);
                if(path==1) {
                    auto decoded=decodeState(project,*pool);
                    VERIFY(decoded);
                    releaseSession(s,*pool);
                    s=*decoded;
                    e.restore(s.active,*pool);
                } else e.command(Command::Recall,s,*pool);
            }
            e.scheduler.begin(48);
            audio.clear();
            std::vector<int> attacks;
            int elapsed=0;
            for(;elapsed<7500 && s.active.held->tap;++elapsed) {
                if(pause && elapsed==350) {
                    s.bypass=true;
                    for(int i=0;i<500;++i) tick();
                    s.bypass=false;
                }
                float peak=tick();

                if(peak>.04f && (attacks.empty() || elapsed-attacks.back()>100))
                    attacks.push_back(elapsed);
            }
            std::printf("q%u bypass=%d path=%d expiry=%d repeats=%zu\n",quality,pause,path,elapsed,attacks.size());
            VERIFY(std::abs(elapsed-double(q.tapFrames())/q.framesPerMs)<=5);
            VERIFY(attacks.size()>=3);
            for(size_t i=1;i<attacks.size();++i)
                VERIFY(std::abs(attacks[i]-attacks[i-1]-250)<=5);
            if(path==1) clean=audio;
            if(path==2) VERIFY(clean==audio);
            for(int i=0;i<260;++i) tick();
            Display d;
            d.mode=2; d.frozen=true;
            e.describe(d);
            VERIFY(!d.tap && std::abs(d.duration-250)>5);
        }
    }
}
}
