#include "CallbackGuard.h"
#include "Rig.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace Steinberg;
using namespace Steinberg::Vst;
void replay(PlugProvider&,const std::filesystem::path&);
void historyModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
void projectModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
void projectStateModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
void voicesModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
void stressModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
void stateModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
void recallModule(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
void moduleContract(PlugProvider&);
void stateContract(PlugProvider&);
void editorContract(PlugProvider&);
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)

static void render(PlugProvider& provider,const std::filesystem::path& root,int rate,int block) {
    auto component=provider.getComponentPtr();
    FUnknownPtr<IAudioProcessor> audio(component);
    ProcessSetup setup{kRealtime,kSample32,block,double(rate)};
    CHECK(audio->setupProcessing(setup)==kResultOk);
    for(auto dir:{kInput,kOutput}) CHECK(component->activateBus(kAudio,dir,0,true)==kResultOk);
    HostProcessData data;
    CHECK(data.prepare(*component,block,kSample32));
    ParameterChanges events(20);
    data.inputParameterChanges=&events;
    CHECK(component->setActive(true)==kResultOk);
    CHECK(audio->setProcessing(true)==kResultOk);
    std::ofstream trace(root/(std::to_string(rate)+".csv"));
    std::ofstream stream(root/(std::to_string(rate)+".f32"),std::ios::binary);
    trace<<"frame,frames,id,offset,value,mask\n";
    int sizes[]={1,block,17,block-1,32,4};
    for(int frame=0,k=0;frame<rate;++k) {
        int n=data.numSamples=std::min(sizes[k%6],rate-frame);
        events.clearQueue();
        int32 index;
        ParamID id=100;
        auto queue=events.addParameterData(id,index);
        CHECK(queue && queue->addPoint(n-1,(frame+n)/double(rate),index)==kResultOk);
        int32 offset;
        double value;
        CHECK(queue->getPoint(index,offset,value)==kResultOk);
        data.inputs[0].silenceFlags=data.outputs[0].silenceFlags=0;
        for(int c=0;c<2;++c) for(int i=0;i<n;++i) {
            data.inputs[0].channelBuffers32[c][i]=.1f*std::sin((frame+i)*(c?.04:.03));
            data.outputs[0].channelBuffers32[c][i]=NAN;
        }
        unsigned mask;
        tresult status;
        {
            cumulus::CallbackGuard guard;
            status=audio->process(data);
            mask=guard.violations();
        }
        trace<<frame<<','<<n<<','<<queue->getParameterId()<<','<<offset<<','<<value<<','<<mask<<'\n';
        CHECK(status==kResultOk && !mask);
        for(int i=0;i<n;++i) for(int c=0;c<2;++c) {
            auto v=data.outputs[0].channelBuffers32[c][i];
            CHECK(std::isfinite(v));
            stream.write(reinterpret_cast<const char*>(&v),sizeof v);
        }
        frame+=n;
    }
    CHECK(audio->setProcessing(false)==kResultOk);
    CHECK(component->setActive(false)==kResultOk);
    CHECK(trace.flush() && stream.flush());
}

int main(int argc,char** argv) try {
    if(argc!=3 && (argc!=4 || std::string_view(argv[3])!="replay")) return 2;
    // The SDK example HostApplication has no-op addRef and release.
    struct Context {
        HostApplication host;
        Context() { PluginContextFactory::instance().setPluginContext(&host); }
        ~Context() { PluginContextFactory::instance().setPluginContext(nullptr); }
    } context;
    std::string error;
    if(std::string_view(argv[2])=="lifecycle") {
        auto cycle=[&] {
            auto loaded=VST3::Hosting::Module::create(argv[1],error);
            CHECK(loaded);
            auto f=loaded->getFactory();
            int effects=0;
            for(auto info:f.classInfos()) if(info.category()==kVstAudioEffectClass) {
                CHECK(info.name()=="Cumulus");
                Rig rig(f,info);
                rig.run(128,.12f);
                ++effects;
            }
            CHECK(effects==1);
        };
#if defined(_MSC_VER) && defined(_DEBUG)
        // Warm the SDK and CRT once. Use the same shared Debug CRT in both images.
        cycle();
        _CrtMemState before{},after{},difference{};
        _CrtMemCheckpoint(&before);
#endif
        for(int i=0;i<100;++i) cycle();
#if defined(_MSC_VER) && defined(_DEBUG)
        _CrtMemCheckpoint(&after);
        if(_CrtMemDifference(&difference,&before,&after)) {
            _CrtMemDumpStatistics(&difference);
            throw std::runtime_error("Debug CRT allocations retained after teardown");
        }
        std::cout<<"No retained Debug CRT allocations\n";
#endif
        std::cout<<"100 module lifecycles completed\n";
        return 0;
    }
    auto module=VST3::Hosting::Module::create(argv[1],error);
    if(!module) throw std::runtime_error("Cannot load staged module: "+error);
    auto factory=module->getFactory();
    int found=0;
    for(auto info:factory.classInfos()) {
        if(info.category()!=kVstAudioEffectClass) continue;
        CHECK(info.name()=="Cumulus");
#ifdef __APPLE__
        if(std::string_view(argv[2])=="editor") {
            extern void editorMac(const VST3::Hosting::PluginFactory&,const VST3::Hosting::ClassInfo&);
            editorMac(factory,info);
            ++found;
            continue;
        }
#endif
        if(std::string_view(argv[2])=="project" || std::string_view(argv[2])=="project_state") {
            if(std::string_view(argv[2])=="project") projectModule(factory,info);
            else projectStateModule(factory,info);
            ++found;
            continue;
        }
        if(std::string_view(argv[2])=="voices") {
            voicesModule(factory,info);
            ++found;
            continue;
        }
        if(std::string_view(argv[2])=="stress") {
            stressModule(factory,info);
            ++found;
            continue;
        }
        if(std::string_view(argv[2])=="state") {
            stateModule(factory,info);
            ++found;
            continue;
        }
        if(std::string_view(argv[2])=="history" || std::string_view(argv[2])=="recall") {
            if(std::string_view(argv[2])=="history") historyModule(factory,info);
            else recallModule(factory,info);
            ++found;
            continue;
        }
        if(std::string_view(argv[2])=="motion" || std::string_view(argv[2])=="character") {
            if(std::string_view(argv[2])=="motion") motionModule(factory,info);
            else characterModule(factory,info);
            ++found;
            continue;
        }
        if(std::string_view(argv[2])=="granular" || std::string_view(argv[2])=="automation") {
            if(std::string_view(argv[2])=="granular") granularModule(factory,info);
            else automationModule(factory,info);
            ++found;
            continue;
        }
        auto provider=owned(new PlugProvider(factory,info,true));
        CHECK(provider->initialize());
        if(argc==4) {replay(*provider,argv[2]); ++found; continue;}
        moduleContract(*provider);
        render(*provider,argv[2],48000,128);
        render(*provider,argv[2],96000,64);
        editorContract(*provider);
        stateContract(*provider);
        ++found;
    }
    CHECK(found==1);
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
