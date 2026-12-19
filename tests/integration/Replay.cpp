#include "Rig.h"
#include "public.sdk/source/common/memorystream.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

// Reproduce a DAW input and its per-block edits on a fresh staged instance.
void replay(PlugProvider& provider,const std::filesystem::path& path) {
    auto component=provider.getComponentPtr();
    FUnknownPtr<IAudioProcessor> audio(component);
    ProcessSetup setup{kRealtime,kSample32,512,44100.};
    VERIFY(audio->setupProcessing(setup)==kResultOk);
    for(auto dir:{kInput,kOutput}) VERIFY(component->activateBus(kAudio,dir,0,true)==kResultOk);
    HostProcessData data;
    VERIFY(data.prepare(*component,512,kSample32));
    ParameterChanges changes(17);
    data.inputParameterChanges=&changes;
    if(std::filesystem::exists(path.string()+".state")) {
        std::ifstream file(path.string()+".state",std::ios::binary);
        std::vector<char> payload(std::istreambuf_iterator<char>(file),{});
        MemoryStream src(payload.data(),payload.size());
        VERIFY(component->setState(&src)==kResultOk);
        src.seek(0,0,nullptr);
        VERIFY(provider.getControllerPtr()->setComponentState(&src)==kResultOk);
        MemoryStream restored;
        VERIFY(component->getState(&restored)==kResultOk);
        std::ofstream check(path.string()+".restored",std::ios::binary);
        VERIFY(check.write(static_cast<char*>(restored.getData()),restored.getSize()));
    }
    VERIFY(component->setActive(true)==kResultOk && audio->setProcessing(true)==kResultOk);
    std::ifstream controls(path.string()+".events");
    std::ifstream source(path.string()+".input",std::ios::binary);
    std::ofstream result(path.string()+".expected",std::ios::binary);
    std::string line;
    while(std::getline(controls,line)) {
        std::istringstream event(line);
        int n;
        VERIFY((event>>n) && n>=0 && n<=512);
        changes.clearQueue();
        int32 index,offset;
        double value;
        ParamID id;
        while(event>>id) {
            VERIFY(event>>offset>>value);
            auto q=changes.addParameterData(id,index);
            VERIFY(q && q->addPoint(offset,value,index)==kResultOk);
        }
        data.numSamples=n;
        data.inputs[0].silenceFlags=data.outputs[0].silenceFlags=0;
        for(int i=0;i<n;++i) for(int c=0;c<2;++c)
            VERIFY(source.read((char*)&data.inputs[0].channelBuffers32[c][i],4));
        {
            cumulus::CallbackGuard guard;
            VERIFY(audio->process(data)==kResultOk && !guard.violations());
        }
        for(int i=0;i<n;++i) for(int c=0;c<2;++c)
            result.write((char*)&data.outputs[0].channelBuffers32[c][i],4);
    }
    VERIFY(source.peek()==EOF && result.flush());
    VERIFY(audio->setProcessing(false)==kResultOk && component->setActive(false)==kResultOk);
}
