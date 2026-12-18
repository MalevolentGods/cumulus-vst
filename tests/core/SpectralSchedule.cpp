#include "engine/Runtime.h"
#include "engine/Engine.h"
#include "engine/StateCodec.h"
#include "engine/Quality.h"
#include <stdexcept>
#include <iostream>
#include <cstring>
using namespace cumulus;
#define VERIFY(x) do { if(!(x)) throw std::runtime_error(#x); } while(false)
// Compare prepared snapshots against a synchronous capture, including
// a queued fragment that crosses a hop after the snapshot was prepared.
static void snapshotTest(unsigned quality) {
    Engine cached, direct;
    auto pool=std::make_unique<Exchange>();
    Session a,b;
    a.active.mode=b.active.mode=3;
    a.active.quality=b.active.quality=quality;
    for(auto e:{&cached,&direct}) {
        e->setup(96000);
        e->restore(a.active,*pool);
    }
    int pos=0;
    auto audio=[&](int n) {
        cached.scheduler.begin(n);
        direct.scheduler.begin(n);
        for(int i=0;i<n;++i,++pos) {
            Frame f{(pos%159-79)*.001f,(pos%57-28)*.002f};
            auto x=cached.process(f,a),y=direct.process(f,b);
            VERIFY(x.l==y.l && x.r==y.r);
        }
    };
    int hop=1024*96/qualities[quality].framesPerMs;
    for(int end:{hop,hop*2-1,hop*3+144,hop*4-192,hop*6+576}) {
        audio(end-pos);
        VERIFY(cached.prepareSpectrum(*pool));
        if(end==hop*2-1) audio(1);
        cached.scheduler.frozen=direct.scheduler.frozen=true;
        cached.hold(a,*pool);
        direct.hold(b,*pool);
        VERIFY(a.active.held && b.active.held);
        auto bytes=encodeState(b,*pool);
        VERIFY(!bytes.empty() && encodeState(a,*pool)==bytes);
        audio(17);
        cached.scheduler.frozen=direct.scheduler.frozen=false;
        cached.hold(a,*pool);
        direct.hold(b,*pool);
    }
    VERIFY(cached.prepareSpectrum(*pool));
    cached.reset(a,*pool);
    for(int i=0;i<8;++i) VERIFY(pool->acquire());
}
int main() {
    for(unsigned quality=0;quality<4;++quality) {
        snapshotTest(quality);
        Runtime r(42);
        Displays displays;
        auto checkDisplay=[&](double position) {
            Display expected;
            expected.mode=3;
            expected.values[0]=position;
            r.describe(expected);
            displays.publish(r.spectrumDisplayVersion(),[&](Display& d,bool reuse) {
                d.mode=3;
                d.values[0]=position;
                r.describe(d,reuse);
            });
            auto shown=displays.read();
            VERIFY(shown.bins==expected.bins && shown.start==expected.start);
            VERIFY(shown.mask==expected.mask && shown.valid==expected.valid);
        };
        Frame wet[32];
        Pcm in[32]{};
        Sound s;
        s.mode=3; s.quality=quality;
        int interval=1024/qualities[quality].framesPerMs;
        auto exchange=std::make_unique<Exchange>();
        for(int h=0;h<18;++h) {
            s.values[0]=h%5*.25;
            s.values[2]=.3+.2*(h%3);
            s.values[3]=h%2?.15:.87;
            s.values[4]=h%3?.8:.2;
            for(int k=0;k<interval;++k) {
                for(int i=0;i<32;++i)
                    in[i]={int16_t((i*571+h*101+k*33)%16000),int16_t(i*129-k*99)};
                r.render(in,nullptr,wet,s,h%4==3,{},h%3!=0);
            }
            auto capture=exchange->acquire();
            VERIFY(capture);
            capture->validMask=r.mask();
            auto data=exchange->writable(*capture);
            VERIFY(r.spectrumPending());
            capture->pendingSpectrum=r.saveSpectrum(data.data());
            VERIFY(capture->pendingSpectrum);
            exchange->seal(*capture);
            Session session;
            session.active=s;
            session.active.held=capture;
            auto bytes=encodeState(session,*exchange);
            VERIFY(!bytes.empty());
            unsigned hash=0;
            std::memcpy(&hash,&bytes[12],4);
            std::cout<<quality<<' '<<h<<' '<<hash<<' '<<r.randomState()<<'\n';
            Runtime recalled;
            recalled.reset(1,quality);
            recalled.restoreSpectrum(data.data(),capture->validMask,true);
            checkDisplay(.25);
            int slices=0;
            while(r.spectrumPending()) {
                r.serviceSpectrum();
                VERIFY(++slices<1024);
                if(slices==97) {
                    auto mid=exchange->acquire();
                    VERIFY(mid);
                    mid->validMask=capture->validMask;
                    mid->pendingSpectrum=r.saveSpectrum(exchange->writable(*mid).data());
                    exchange->seal(*mid);
                    session.active.held=mid;
                    VERIFY(encodeState(session,*exchange)==bytes);
                    exchange->release(*mid);
                }
            }
            // Rotate through every display slot, including slots from a
            // prior plane, then change Position without changing the bins.
            for(int i=0;i<7;++i) checkDisplay(i/6.);
            for(int i=0;i<1024;++i) recalled.serviceSpectrum();
            for(Runtime* reader:{&r,&recalled}) {
                auto ready=exchange->acquire();
                VERIFY(ready);
                ready->validMask=reader->mask();
                VERIFY(!reader->saveSpectrum(exchange->writable(*ready).data()));
                exchange->seal(*ready);
                session.active.held=ready;
                VERIFY(encodeState(session,*exchange)==bytes);
                exchange->release(*ready);
            }
            // Check that the temporary analysis window never leaks into
            // the next live frame, even after releasing Freeze immediately.
            Runtime fresh;
            fresh.reset(1,quality);
            auto decoded=decodeState(bytes,*exchange);
            VERIFY(decoded && decoded->active.held);
            auto canonical=*decoded->active.held;
            fresh.restoreSpectrum(exchange->read(canonical).data(),canonical.validMask);
            releaseSession(*decoded,*exchange);
            for(int j=0;j<interval*3;++j) {
                Frame a[32],b[32];
                recalled.render(in,nullptr,a,s,false,{});
                fresh.render(in,nullptr,b,s,false,{});
                VERIFY(std::memcmp(a,b,sizeof a)==0);
            }
            if(h==17) {
                r.reset(1,quality);
                checkDisplay(.5);
                r.restoreSpectrum(data.data(),capture->validMask,true);
                checkDisplay(.75);
            }
            exchange->release(*capture);
        }
    }
}
