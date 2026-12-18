#pragma once
#include <cstdio>
#include <cstdlib>
#include <bit>
#include <filesystem>
#include <future>

// One fresh module host per cell. Keep all file access outside the timed loop.
namespace {
struct MatrixCall { uint64_t start,mid,end,due,finish; };
static_assert(sizeof(MatrixCall)==40);

int matrixMac(char** argv) {
    const int rate=std::stoi(argv[3]), block=std::stoi(argv[4]), count=std::stoi(argv[6]);
    const int mode=std::stoi(argv[7]), variant=std::stoi(argv[8]);
    const std::string layout=argv[5], kind=argv[9];
    const std::filesystem::path dir=argv[10];
    const int quality=block?variant:0, size=block?block:64, sides=block?1:2;
    const bool live=kind=="real-time";
    VERIFY(rate==44100 || rate==48000 || rate==96000);
    VERIFY(block==0 || block==64 || block==128 || block==256 || block==512 || block==1024);
    VERIFY((count==1 || count==2) && mode>=0 && mode<4 && quality>=0 && quality<4);
    VERIFY((live || kind=="offline") && (layout=="dual-mono" || layout=="stereo"));
    VERIFY(block || (variant>0 && variant<64 && mode==3));
    HostApplication host;
    PluginContextFactory::instance().setPluginContext(&host);
    std::string error;
    auto module=VST3::Hosting::Module::create(argv[1],error);
    VERIFY(module);
    auto factory=module->getFactory();
    std::vector<std::unique_ptr<Rig>> tracks;
    const int latency=int(std::lround(.004*rate));
    for(auto info:factory.classInfos()) if(info.category()==kVstAudioEffectClass) {
        VERIFY(info.name()=="Cumulus");
        for(int i=0;i<count;++i) {
            auto& r=*tracks.emplace_back(std::make_unique<Rig>(factory,info,rate));
            auto c=r.provider->getComponentPtr();
            VERIFY(r.audio->setProcessing(false)==kResultOk && c->setActive(false)==kResultOk);
            ProcessSetup setup{live?kRealtime:kOffline,kSample32,size,double(rate)};
            VERIFY(r.audio->setupProcessing(setup)==kResultOk);
            // HostProcessData reuses the Rig's 128-frame allocation on a
            // size-only change unless the old buffers are explicitly released.
            r.data.unprepare();
            VERIFY(r.data.prepare(*c,size,kSample32));
            r.data.inputParameterChanges=&r.events;
            r.data.processMode=setup.processMode;
            VERIFY(r.audio->getLatencySamples()==latency);
            if(quality) {
                auto msg=owned(new HostMessage);
                msg->setMessageID("CMLS/1/quality");
                auto attr=msg->getAttributes();
                attr->setInt("sequence",1);
                attr->setInt("generation",r.status("generation"));
                attr->setInt("quality",quality);
                FUnknownPtr<IConnectionPoint> link(c);
                VERIFY(link->notify(msg)==kResultOk);
            }
            VERIFY(c->setActive(true)==kResultOk && r.audio->setProcessing(true)==kResultOk);
        }
    }
    VERIFY(tracks.size()==size_t(count));
    std::vector<float> source(2*24*32000);
    std::ifstream input(dir.parent_path()/(layout+".f32"),std::ios::binary);
    VERIFY(input.read(reinterpret_cast<char*>(source.data()),source.size()*sizeof(float)));
    auto blocks=[&](int seconds){return (seconds*rate+size-1)/size;};
    // CUMULUS_MATRIX_SECONDS="warm,measure" shortens the paced workload (default 10,60).
    // Live and offline fingerprints both cover min(26 s, warm + measure).
    int warmSeconds=10, measureSeconds=60;
    if(const char* env=std::getenv("CUMULUS_MATRIX_SECONDS"))
        VERIFY(std::sscanf(env,"%d,%d",&warmSeconds,&measureSeconds)==2 && warmSeconds>=1 && measureSeconds>=1);
    const int window=std::min(26,warmSeconds+measureSeconds);
    const int periods=live?blocks(warmSeconds)+blocks(measureSeconds):blocks(window);
    std::vector<MatrixCall> calls(periods*sides);
    int onset[2][2]={{-1,-1},{-1,-1}};
    uint64_t hash=14695981039346656037ULL;
    int pos=0;
    auto prepare=[&](int step,int n) {
        for(int k=0;k<count;++k) {
            auto& r=*tracks[k];
            r.events.clearQueue();
            if(!step) {
                r.point(111,mode/3.); r.point(105,0); r.point(103,.96);
                r.point(107,.92); r.point(108,.94);
            }
            if(pos<=rate/20 && pos+n>rate/20) r.point(105,1,rate/20-pos);
            if(!block) {
                if(step%501==0) r.point(100,.15+.7*((step/501)%2),step%n);
                if(step%1501==813) r.point(109,1-(step/1501)%2);
            } else {
                for(int lane:{0,1,2,3,4,6,7,8}) {
                    double v=((step*13+lane*47+211*k)%1024)/1024.;
                    if(lane==3 || lane>=7) v=.92+.07*v;
                    if(step || (lane!=3 && lane<7)) r.point(100+lane,v,step%n);
                }
                if(step%37==3) {r.point(110,1,2);r.point(110,0,4);}
                if(pos/rate!=(pos+n)/rate) r.point(109,((pos+n)/rate)%2,n-1);
            }
            auto& d=r.data;
            d.numSamples=n;
            d.inputs[0].silenceFlags=d.outputs[0].silenceFlags=0;
            for(int i=0;i<n;++i) {
                const int frame=pos+i;
                const int phase=frame%(26*rate);
                const int index=(int(int64_t(phase)*32000/rate)+k*256000)%768000;
                for(int c=0;c<2;++c) {
                    d.inputs[0].channelBuffers32[c][i]=frame==0?.25f:
                        frame<rate/20 || phase>=24*rate?0.f:source[2*index+c];
                    d.outputs[0].channelBuffers32[c][i]=NAN;
                }
            }
        }
    };
    prepare(0,block?size:variant);
    mach_timebase_info_data_t timebase{};
    VERIFY(mach_timebase_info(&timebase)==KERN_SUCCESS);
    // Like C6, separate the audio thread from module loading and setup.
    auto process=[&] {
        Pacer pace(live,rate,size);
        // Arm the device schedule ahead of playback. Do not call the
        // plug-in or consume any warm-up periods during this lead time.
        if(live) pace.origin+=pace.ticks(rate/20);
        for(int p=0;p<periods;++p) {
            pace.wait();
            for(int side=0;side<sides;++side) {
                const int step=p*sides+side, n=block?size:(side?size-variant:variant);
                prepare(step,n);
                auto& a=*tracks[0];
                auto& b=*tracks[count-1];
                const auto start=stamp();
                const auto ra=a.audio->process(a.data);
                const auto mid=stamp();
                const auto rb=count==2?b.audio->process(b.data):kResultOk;
                const auto end=count==2?stamp():mid;
                calls[step]={start,mid,end,pace.deadline,0};
                VERIFY(ra==kResultOk && rb==kResultOk);
                for(int k=0;k<count;++k) for(int c=0;c<2;++c) for(int i=0;i<n;++i) {
                    const float sample=tracks[k]->sample(i,c);
                    VERIFY(std::isfinite(sample));
                    if(onset[k][c]<0 && sample!=0) {
                        onset[k][c]=pos+i;
                        if(std::abs(latency-pos-i)>1 || sample!=.25f) std::cerr<<"onset "<<pos+i<<" expected "<<latency<<" value "<<sample<<" channel "<<c<<std::endl;
                        VERIFY(std::abs(latency-pos-i)<=1 && sample==.25f);
                    }
                    if(pos+i<window*rate)
                        hash=(hash^std::bit_cast<uint32_t>(sample))*1099511628211ULL;
                }
                pos+=n;
            }
            const auto finish=stamp();
            for(int side=0;side<sides;++side) calls[p*sides+side].finish=finish;
        }
        pace.stop();
        return pace.maxLate;
    };
    const auto maxWake=live?std::async(std::launch::async,process).get():process();
    std::ofstream raw(dir/"ticks.bin",std::ios::binary);
    raw.write(reinterpret_cast<const char*>(calls.data()),calls.size()*sizeof(MatrixCall));
    VERIFY(raw.flush());
    std::ofstream out(dir/"capture.json");
    out<<R"({"cell":[)"<<rate<<','<<block<<",\""<<layout<<"\","<<count<<','<<mode<<','<<variant
       <<",\""<<kind<<R"("],"periods":)"<<periods<<R"(,"tick_ns":[)"<<timebase.numer<<','<<timebase.denom
       <<R"(],"max_wake_ns":)"<<maxWake<<R"(,"audio":")"<<hash<<R"(","frames_compared":)"<<window*rate
       <<R"(,"latency":)"<<latency<<R"(,"measured":[)";
    for(int k=0;k<count;++k) {
        auto& r=*tracks[k];
        VERIFY(r.status("mode")==mode && r.status("quality")==quality);
        VERIFY(onset[k][0]>=0 && onset[k][1]>=0);
        if(k) out<<',';
        out<<'['<<onset[k][0]<<','<<onset[k][1]<<']';
    }
    out<<"]}\n";
    VERIFY(out.flush());
    return 0;
}
}
