// T019 feasibility only. Measure the cost of servicing an entire audited
// stereo hop at its boundary or incrementally. This is not the production DSP or a C6 run.
#include "clouds/dsp/parameters.h"
#include "clouds/dsp/pvoc/phase_vocoder.h"
#include "clouds/resources.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <numbers>
#include <numeric>
#include <string_view>
#include <vector>

#include "SlicedHop.h"
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <sys/resource.h>
#endif

namespace {
using Frame = clouds::FloatFrame;
constexpr int core = 32000, taps = 64;

struct Filter {
    using Row = std::array<float,taps>;
    std::vector<Row> table;
    int step, limit, phase = 0;
    Frame history[2*taps]{};
    int cursor = 0;

    Filter(int input, int output) : step(output/std::gcd(input,output)),
                                    limit(input/std::gcd(input,output)) {
        const double cutoff = .92 * std::min(1., double(output)/input);
        table.resize(step);
        for (int p=0; p<step; ++p) {
            double sum=0;
            for (int j=0; j<taps; ++j) {
                double x = j-31.-double(p)/step;
                double w = .5+.5*std::cos(std::numbers::pi*x/32.);
                double a = std::numbers::pi*x*cutoff;
                sum += table[p][j] = float(w*(a==0 ? 1 : std::sin(a)/a));
            }
            for (auto& k:table[p]) k/=sum;
        }
    }

    void store(Frame f) {
        cursor=(cursor+taps-1)%taps;
        history[cursor]=history[cursor+taps]=f;
    }
    Frame sample(int p) const {
        Frame y{};
        for (int j=0; j<taps; ++j) {
            y.l+=history[cursor+j].l*table[p][j];
            y.r+=history[cursor+j].r*table[p][j];
        }
        return y;
    }
    template<class Emit> void push(Frame f, Emit emit) {
        store(f);
        phase+=step;
        while (phase>=limit) {
            phase-=limit;
            emit(sample(phase));
        }
    }
};

// Vary pending controls while a hop is in flight. Each hop sees only
// the values at the boundary where the audited Buffer() would run.
void controls(clouds::Parameters& p,int frame) {
    p.position=.1f+.8f*float((frame/32)%128)/127.f;
    p.freeze=(frame/1024)%4==2;
}
struct Probe {
    Filter down, up;
    alignas(64) std::byte arena[2][65408]{};
    clouds::PhaseVocoder voice;
    clouds::Parameters params{};
    SlicedHop sliced{params};
    Frame in[32]{}, out[32]{};
    int samples=0;
    double checksum=0;
    explicit Probe(int rate): down(rate,core), up(core,rate) {
        void* blocks[]={arena[0],arena[1]};
        size_t sizes[]={sizeof arena[0],sizeof arena[1]};
        voice.Init(blocks,sizes,clouds::lut_sine_window_4096,4096,2,16,core);
        params.position=.38f;
        params.pitch=5;
        params.spectral={.81f,.33f,.78f,.6f};
    }
    // The queue always spans four host frames. A rendered prefix is
    // followed by raw input in chronological order. Controls in this probe
    // are derived from the processed sample index, never the arrival block.
    static constexpr int depth=4;
    Frame queue[depth]{};
    int pending=0;

    Frame convert(Frame input,bool tiny,bool conversionOnly) {
        auto v=up.sample(up.phase);
        up.phase=(up.phase+up.limit)%up.step;
        down.push(input,[&](Frame f) {
            if(++samples%32==0) controls(params,samples);
            up.store(conversionOnly?f:sliced.step(f,tiny));
        });
        return v;
    }

    void stream(const Frame* input,Frame* output,int n,bool buffered,bool conversionOnly) {
        if(!buffered) {
            for(int i=0;i<n;++i) output[i]=convert(input[i],n<=2,conversionOnly);
            return;
        }
        // In a long run of tiny calls convert only what is due now.
        // For n > depth prepare everything, costing at most n + depth.
        int ready=depth-pending;
        int required=std::min(n,depth);
        for(int i=ready;i<required;++i) queue[i]=convert(queue[i],n<=2,conversionOnly);
        std::copy_n(queue,required,output);
        if(n<=depth) {
            std::memmove(queue,queue+n,(depth-n)*sizeof(Frame));
            std::copy_n(input,n,queue+depth-n);
            pending=std::min(depth,pending+n);
            return;
        }
        pending=0;
        for(int i=0;i<n-depth;++i) output[i+depth]=convert(input[i],false,conversionOnly);
        for(int i=0;i<depth;++i) queue[i]=convert(input[n-depth+i],false,conversionOnly);
    }

    void process(const Frame* input,int n,bool splitWork,bool conversionOnly,bool buffered) {
        if(splitWork) {
            Frame result[64];
            stream(input,result,n,buffered,conversionOnly);
            for(int i=0;i<n;++i) checksum+=result[i].l*result[i].l+result[i].r*result[i].r;
            return;
        }
        for(int i=0;i<n;++i) {
            down.push(input[i],[&](Frame f) {
                if((samples+1)%32==0) controls(params,samples+1);
                in[samples%32]=f;
                if(++samples%32) return;
                voice.Process(params,in,out,32);
                voice.Buffer();
                for(auto x:out) up.push(x,[&](Frame v){checksum+=v.l*v.l+v.r*v.r;});
            });
        }
    }
};

// Compare both channels across the whole stream, including the last
// pending samples. Long one-frame sequences exhaust the ready prefix.
bool checkBuffer(int rate,bool conversionOnly) {
    constexpr int depth=Probe::depth;
    int length=(12288*rate+core-1)/core;
    std::vector<Frame> input(length+depth),direct(length),delayed(length+depth);
    for(int i=0;i<length;++i) input[i]={.12f*std::sin(i*.3f),.09f*std::cos(i*.73f)};
    auto reference=std::make_unique<Probe>(rate);
    auto candidate=std::make_unique<Probe>(rate);
    stmlib::Random::Seed(42);
    reference->stream(input.data(),direct.data(),length,false,conversionOnly);
    stmlib::Random::Seed(42);
    constexpr int pattern[]={1,63,2,62,4,60,8,56,16,48,32,32,63,1,4,5,3,2,64};
    int peakPending=0,extra=0;
    for(int pos=0,index=0;pos<length+depth;++index) {
        int n=pos<length/2 ? 1 : pattern[index%std::size(pattern)];
        n=std::min(n,length+depth-pos);
        int prior=candidate->pending;
        candidate->stream(input.data()+pos,delayed.data()+pos,n,true,conversionOnly);
        peakPending=std::max(peakPending,candidate->pending);
        extra=std::max(extra,prior-candidate->pending);
        pos+=n;
    }
    for(int i=0;i<length+depth;++i) {
        auto expected=i<depth?Frame{}:direct[i-depth];
        if(expected.l!=delayed[i].l || expected.r!=delayed[i].r) {
            std::cerr<<"Queue mismatch at "<<rate<<" Hz frame "<<i<<"\n";
            return false;
        }
    }

    auto impulse=[rate](bool buffered) {
        auto probe=std::make_unique<Probe>(rate);
        Frame stimulus[512]{},response[512]{};
        stimulus[0]={1.f,1.f};
        for(int i=0;i<512;++i) probe->stream(stimulus+i,response+i,1,buffered,true);
        auto peak=std::max_element(response,response+512,[](Frame a,Frame b){
            return std::abs(a.l)<std::abs(b.l);
        });
        return std::abs(peak->l)>0 ? int(peak-response) : -1;
    };
    int directPeak=impulse(false),peak=impulse(true);
    std::cout<<R"({"rate":)"<<rate<<R"(,"matched_frames":)"<<length
             <<R"(,"max_pending":)"<<peakPending<<R"(,"max_extra_work":)"<<extra
             <<R"(,"direct_peak_frame":)"<<directPeak<<R"(,"peak_frame":)"<<peak<<"}";
    return directPeak>0 && peak==directPeak+depth && peak+(rate+999)/1000<=std::lround(rate*.004);
}

// Single-threaded probe. Sample process context switches outside the
// measured interval. An interrupt without a context switch is invisible.
long switches() {
#ifdef __APPLE__
    rusage usage{};
    if(getrusage(RUSAGE_SELF,&usage)) std::abort();
    return usage.ru_nivcsw;
#else
    return 0;
#endif
}

#include "Pacer.h"

struct Stats {
    int inputHops=0,queued=0,maxPending=0,peakConversions=0;
    int64_t firstInput=-1;
    int interrupted=0;
    size_t peakCall=0;
    bool peakInterrupted=false;
    std::vector<long long> ns;
    int hops=0,peakSlice=0,peakFrames=0;
    long long hopPeak=0, conversionPeak=0;
    void add(long long elapsed,bool hop,int slice,int frames,bool switched,int conversions) {
        interrupted+=switched;
        if(elapsed>std::max(hopPeak,conversionPeak)) {
            peakConversions=conversions;
            peakCall=ns.size()+1;
            peakInterrupted=switched;
            peakSlice=slice;
            peakFrames=frames;
        }
        ns.push_back(elapsed);
        hops+=hop;
        auto& peak=hop?hopPeak:conversionPeak;
        peak=std::max(peak,elapsed);
    }
    bool report(int rate,int split,int frames,int count,const Pacer& pace) {
        auto first=ns.front();
        std::sort(ns.begin(),ns.end());
        double deadline=frames*1e9/rate;
        auto p99=ns[(ns.size()*99-1)/100], worst=ns.back();
        bool ok=!pace.late && inputHops && (hops || queued) && conversionPeak && p99<=.2*count*deadline && worst<=.35*count*deadline;
        std::cout<<"{\"rate\":"<<rate<<",\"split\":"<<split<<",\"frames\":"<<frames
                 <<R"(,"first_input_frame":)"<<firstInput<<R"(,"peak_conversions":)"<<peakConversions
                 <<R"(,"input_hops":)"<<inputHops<<R"(,"queued_calls":)"<<queued
                 <<R"(,"max_pending":)"<<maxPending
                 <<R"(,"peak_call":)"<<peakCall<<R"(,"first_ns":)"<<first
                 <<R"(,"periods":)"<<pace.periods<<R"(,"late_periods":)"<<pace.late
                 <<R"(,"max_wake_late_ns":)"<<pace.maxLate<<R"(,"calls":)"<<ns.size()
                 <<R"(,"interrupted_calls":)"<<interrupted<<R"(,"peak_interrupted":)"<<peakInterrupted
                 <<",\"peak_slice\":"<<peakSlice<<",\"peak_core_frames\":"<<peakFrames
                 <<",\"instances\":"<<count<<",\"stereo_hops\":"<<hops
                 <<",\"non_boundary_calls\":"<<ns.size()-hops<<",\"non_boundary_max_ns\":"<<conversionPeak
                 <<",\"hop_max_ns\":"<<hopPeak<<",\"p99_ns\":"<<p99<<",\"max_ns\":"<<worst
                 <<",\"p99_fraction\":"<<p99/deadline<<",\"max_fraction\":"<<worst/deadline
                 <<",\"misses\":"<<(ns.end()-std::upper_bound(ns.begin(),ns.end(),deadline))
                 <<",\"pass\":"<<ok<<"}";
        return ok;
    }
};
}

int main(int argc,char** argv) {
    bool buffered=false,paced=false,smoke=false,sliced=false,conversionOnly=false;
    for(int i=1;i<argc;++i) {
        if(std::string_view(argv[i])=="--paced") paced=true;
        else if(std::string_view(argv[i])=="--buffered") buffered=true;
        else if(std::string_view(argv[i])=="--smoke") smoke=true;
        else if(std::string_view(argv[i])=="--sliced") sliced=true;
        else if(std::string_view(argv[i])=="--conversion") conversionOnly=sliced=true;
        else return 2;
    }
    if(buffered && !sliced) return 2;
    bool pass=true,first=true;
    Frame input[64];
    for(int i=0;i<64;++i) input[i]={.12f*std::sin(i*.3f),.09f*std::cos(i*.73f)};
    // The reference uses a process-global generator. Replay from the same seed.
    auto check=std::make_unique<Probe>(core);
    stmlib::Random::Seed(42);
    std::vector<Frame> expected;
    int changes=0;
    for(int i=0;i<384;++i) {
        bool frozen=check->params.freeze;
        controls(check->params,(i+1)*32);
        check->voice.Process(check->params,input,check->out,32);
        check->voice.Buffer();
        changes+=frozen!=check->params.freeze;
        expected.insert(expected.end(),check->out,check->out+32);
    }
    stmlib::Random::Seed(42);
    for(int i=0;i<int(expected.size());++i) {
        controls(check->params,i+1);
        Frame y=check->sliced.step(input[i%32],true);
        if(y.l!=expected[i].l || y.r!=expected[i].r) {
            std::cerr<<"Different sample at "<<i<<" "<<y.l<<" vs "<<expected[i].l<<"\n";
            return 2;
        }
    }
    std::cout<<std::boolalpha<<"{\"compared_frames\":"<<expected.size()<<",\"freeze_changes\":"<<changes
             <<",\"max_deferred\":"<<check->sliced.maxDeferred
             <<",\"reference_match\":true,\"slices_per_hop\":"
             <<(conversionOnly?0:sliced?check->sliced.peak:1)<<",\"sliced\":"<<sliced
             <<",\"conversion_only\":"<<conversionOnly<<",\"smoke\":"<<smoke
             <<R"(,"taps":64,"paced":)"<<paced
             <<R"(,"buffer_frames":)"<<(buffered?Probe::depth:0)<<R"(,"alignment":[)";
    if(buffered) {
        auto savedState=stmlib::Random::state();
        for(int rate:{44100,48000,96000}) {
            if(rate!=44100) std::cout<<",";
            if(!checkBuffer(rate,conversionOnly)) return 2;
        }
        stmlib::Random::Seed(savedState);
    }
    std::cout<<R"(],"cells":[)";
    for(int rate:{44100,48000,96000}) for(int count:{1,2}) for(int split:{1,2,4,8,16,32,63,64}) {
        auto a=std::make_unique<Probe>(rate);
        auto b=std::make_unique<Probe>(rate);
        Stats stats[65];
        // Touch the timing storage before the first invocation.
        for(int f:{split,64-split}) if(f) {
            stats[f].ns.resize(16384);
            stats[f].ns.clear();
        }
        int64_t position=0;
        auto call=[&](int frames,bool timed) {
            int pending=a->pending;
            int before=a->samples;
            int slice=a->sliced.busy?a->sliced.slices:0;
            long prior=paced?switches():0;
            auto start=std::chrono::steady_clock::now();
            a->process(input,frames,sliced,conversionOnly,buffered);
            if(count==2) b->process(input,frames,sliced,conversionOnly,buffered);
            auto end=std::chrono::steady_clock::now();
            if(timed) {
                bool switched=paced && prior!=switches();
                auto& row=stats[frames];
                if(row.ns.empty()) row.firstInput=position;
                row.add(std::chrono::duration_cast<std::chrono::nanoseconds>(end-start).count(),
                        before/1024!=a->samples/1024,slice,a->samples-before,switched,frames+pending-a->pending);
                row.inputHops+=position*core/(1024*rate)!=(position+frames)*core/(1024*rate);
                row.queued+=a->pending==frames+pending;
                row.maxPending=std::max(row.maxPending,a->pending);
            }
            position+=frames;
        };
        Pacer pace(paced,rate);
        auto period=[&] {
            pace.wait();
            call(split,true);
            if(split!=64) call(64-split,true);
            pace.finish();
        };
        // Include the very first call before any untimed grid adjustment.
        period();
        // Shift the 64-frame grid so even the one-frame half sees a hop.
        for(int hop=1;hop<=(smoke?8:128);++hop) {
            int64_t boundary=(int64_t(hop)*1024*rate+core-1)/core;
            int64_t target=boundary-1-((hop-1)%64);
            if(smoke) target=boundary-1-(hop%2?0:63);
            if(int shift=int((target-position)%64)) call(shift,false);
            // A short second fragment can hold the boundary in the
            // queue. Charge its service to the next timed period,
            // never to the untimed grid adjustment or teardown.
            while(position<=target || a->samples/1024<hop) period();
            if(a->samples!=(position-a->pending)*core/rate ||
               (count==2 && (b->samples!=a->samples || b->pending!=a->pending))) return 2;
        }
        pace.stop();
        if(!std::isfinite(a->checksum+b->checksum) || a->checksum<=0 || (count==2 && b->checksum<=0)) return 2;
        for(int frames=1;frames<=64;++frames) if(!stats[frames].ns.empty()) {
            if(!first) std::cout<<",\n";
            first=false;
            pass &= stats[frames].report(rate,split,frames,count,pace);
        }
    }
    std::cout<<"],\"pass\":"<<pass<<"}\n";
    return pass || smoke ? 0 : 1;
}
