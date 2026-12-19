// Tape character, safer feedback and grain envelopes (BEADS_UPDATE.md,
// items 3 to 5).
#include "dsp/Character.h"
#include "clouds/dsp/grain.h"
#include "engine/Runtime.h"
#include "engine/Session.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace cumulus;
#define CHECK(x) do {if(!(x)) {std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::exit(1);}} while(false)

namespace {
constexpr float tau=6.2831853f;

std::vector<clouds::FloatFrame> sine(float hz,unsigned frames,float level=.5f) {
    std::vector<clouds::FloatFrame> out(frames);
    for(unsigned i=0;i<frames;++i) {
        float v=level*std::sin(tau*hz*i/Tape::rate);
        out[i]={v,-v};
    }
    return out;
}

void run(Tape& t,std::vector<clouds::FloatFrame>& x,float amount) {
    for(size_t i=0;i+32<=x.size();i+=32) t.process(&x[i],32,amount);
}

double rms(const std::vector<clouds::FloatFrame>& x,size_t from) {
    double sum=0;
    for(size_t i=from;i<x.size();++i) sum+=x[i].l*x[i].l;
    return std::sqrt(sum/double(x.size()-from));
}

void saturation() {
    for(float x=-4;x<=4;x+=.01f) CHECK(saturate(x,0)==x);
    CHECK(std::abs(saturate(.01f,1)-.01f)<1e-4f);
    float full=saturate(1,1);
    CHECK(full>.7f && full<.85f);
    for(float x=-10;x<=10;x+=.05f) CHECK(std::abs(saturate(x,1))<=1.f);
}

void tapeOff() {
    // At zero Tape leaves the signal untouched, bit for bit.
    Tape t;
    t.init(5);
    auto x=sine(440,32000),y=x;
    run(t,y,0);
    for(size_t i=0;i<x.size();++i) CHECK(x[i].l==y[i].l && x[i].r==y[i].r);
}

void tapeWow() {
    // Full Tape: the pitch of a 1 kHz tone wanders by a few cents to a few
    // tens of cents, and the wander is reproducible from the seed.
    Tape t;
    t.init(5);
    auto x=sine(1000,32000*6);
    run(t,x,1);
    std::vector<double> crossings;
    for(size_t i=32000;i+1<x.size();++i)
        if(x[i].l<=0 && x[i+1].l>0) crossings.push_back(i+x[i].l/(x[i].l-x[i+1].l));
    double low=1e9,high=0;
    for(size_t i=20;i<crossings.size();i+=20) {
        double hz=20*Tape::rate/(crossings[i]-crossings[i-20]);
        low=std::min(low,hz);
        high=std::max(high,hz);
    }
    double cents=1200*std::log2(high/low);
    std::printf("tape wow %.1f cents\n",cents);
    CHECK(cents>5 && cents<80);

    Tape again,other;
    again.init(5);
    other.init(6);
    auto a=sine(1000,32000*6),b=a;
    run(again,a,1);
    run(other,b,1);
    bool same=true,differs=false;
    for(size_t i=0;i<x.size();++i) {
        same&=a[i].l==x[i].l;
        differs|=b[i].l!=x[i].l;
    }
    CHECK(same && differs);
}

void tapeTone() {
    // Full Tape darkens: 10 kHz loses well over half its level, 300 Hz keeps it.
    for(auto [hz,lo,hi]:{std::tuple{10000.f,0.,.5},std::tuple{300.f,.9,1.1}}) {
        Tape t;
        t.init(1);
        auto x=sine(hz,32000);
        run(t,x,1);
        double ratio=rms(x,8000)/(.5/std::sqrt(2.));
        std::printf("tape %g Hz ratio %.3f\n",hz,ratio);
        CHECK(ratio>lo && ratio<hi);
    }
}

void tapeRamp() {
    // Turning Tape up from zero does not jump: a tiny amount stays very close
    // to the dry signal.
    Tape t;
    t.init(2);
    auto x=sine(200,32000),y=x;
    run(t,y,.001f);
    double worst=0;
    for(size_t i=0;i<x.size();++i) worst=std::max(worst,double(std::abs(x[i].l-y[i].l)));
    CHECK(worst<.02);
}

void tapeFade() {
    // Bright material too: switching Tape on with a tiny amount mid-stream
    // fades the tone filter in instead of cutting the highs at once.
    Tape t;
    t.init(4);
    auto x=sine(15000,6400,.4f),hum=sine(200,6400,.4f);
    for(size_t i=0;i<x.size();++i) x[i].l+=hum[i].l, x[i].r+=hum[i].r;
    auto y=x;
    for(size_t i=0;i<3200;i+=32) t.process(&y[i],32,0);
    for(size_t i=3200;i<y.size();i+=32) t.process(&y[i],32,.001f);
    double worst=0;
    for(size_t i=3200;i<x.size();++i) worst=std::max(worst,double(std::abs(x[i].l-y[i].l)));
    std::printf("tape fade worst %.4f\n",worst);
    CHECK(worst<.02);
}

void limiter() {
    Limiter quiet(.8f);
    for(int i=0;i<1000;++i) CHECK(quiet.gain(.5f,-.7f)==1.f);
    Limiter loud(.8f);
    for(int i=0;i<1000;++i) {
        float v=3*std::sin(i*.1f);
        float g=loud.gain(v,0);
        CHECK(std::abs(v*g)<=.8f+1e-6f);
    }
}

struct Rig {
    Runtime r{9};
    Sound s;
    Frame wet[32]{};
    double peak=0;
    double render(int blocks,float level) {
        Pcm in[32];
        double sum=0;
        for(int b=0;b<blocks;++b) {
            for(int i=0;i<32;++i) {
                auto v=int16_t(level*32767*std::sin(tau*220*(b*32+i)/32000.f));
                in[i]={v,v};
            }
            r.render(in,nullptr,wet,s,false,{});
            for(auto& w:wet) {
                CHECK(std::isfinite(w.l) && std::isfinite(w.r));
                peak=std::max({peak,double(std::abs(w.l)),double(std::abs(w.r))});
                sum+=w.l*w.l;
            }
        }
        return std::sqrt(sum/(blocks*32.));
    }
};

void boostedFeedback() {
    // Clouds' own loop overshoots full scale at high Feedback. With boost the
    // limiter holds the wet signal under full scale, and moderate Feedback
    // keeps ringing long after the input stops.
    for(double feedback:{.6,1.}) {
        Rig plain,boosted;
        for(auto* r:{&plain,&boosted}) {
            r->s.values={.5,.6,.5,.7,.5,1,.5,feedback,0};
            r->s.mode=1;
            r->r.changeMode(1);
        }
        boosted.s.boost=1;
        double tail[2];
        for(int k=0;k<2;++k) {
            auto& r=k?boosted:plain;
            r.render(1000,.8f);
            r.render(3000,0);
            tail[k]=r.render(2000,0);
        }
        std::printf("feedback %.1f tail %.4f/%.4f peak %.3f/%.3f\n",feedback,tail[0],tail[1],plain.peak,boosted.peak);
        CHECK(boosted.peak<=.951);
        if(feedback==1) CHECK(plain.peak>1);
        else CHECK(tail[1]>.1 && tail[1]>5*tail[0]);
    }
}

void tapeInLoop() {
    // Tape at full in a feedback loop is reproducible and finite.
    Rig a,b;
    for(auto* r:{&a,&b}) {
        r->s.values={.5,.6,.5,.7,.5,1,.5,.8,.3};
        r->s.tape=1;
        r->render(2000,.5f);
    }
    for(int i=0;i<32;++i) CHECK(a.wet[i].l==b.wet[i].l && a.wet[i].r==b.wet[i].r);
}
}

// Grain envelope skew: the peak moves from the middle toward the start
// (percussive) or the end (reverse); zero is the upstream triangle.
std::vector<float> envelope(float skew,float shape=.4f) {
    clouds::Grain g;
    g.Init();
    g.Start(0,4096,0,1000,65536,shape,1,1,clouds::GRAIN_QUALITY_MEDIUM,skew);
    std::vector<float> out(1000,-2.f);
    g.RenderEnvelope<false,clouds::GRAIN_QUALITY_LOW>(out.data(),out.size());
    return out;
}
size_t crest(const std::vector<float>& v) {
    return size_t(std::max_element(v.begin(),v.end())-v.begin());
}
void grainEnvelope() {
    auto flat=envelope(0);
    float phase=0,step=2.f/1000.f;
    for(size_t i=0;i<flat.size() && phase<2.f;++i,phase+=step)
        CHECK(flat[i]==(phase>=1.f?2.f-phase:phase));
    auto hit=envelope(-1),rev=envelope(1);
    std::printf("envelope crest %zu %zu %zu\n",crest(hit),crest(flat),crest(rev));
    CHECK(crest(hit)<15 && crest(rev)>985 && crest(flat)>=495 && crest(flat)<=505);
    // Percussive falls for most of the grain, reverse rises for most of it.
    CHECK(hit[100]>hit[500] && hit[500]>hit[900] && rev[100]<rev[500] && rev[500]<rev[900]);
    // Halfway settings move the peak halfway.
    auto half=crest(envelope(.5f));
    CHECK(half>720 && half<770);
    for(float v:hit) CHECK(v>=0 && v<=1.0001f);
}

int main() {
    grainEnvelope();
    saturation();
    tapeOff();
    tapeWow();
    tapeTone();
    tapeRamp();
    tapeFade();
    limiter();
    boostedFeedback();
    tapeInLoop();
    std::puts("character ok");
}
