#include "Plugin.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include <algorithm>
#include <bit>
#include <cmath>
#ifdef __APPLE__
#include <mach-o/getsect.h>
#include <mach-o/loader.h>
#include <unistd.h>
extern "C" const mach_header_64 __dso_handle;
#endif

namespace cumulus {
tresult Processor::initialize(FUnknown* host) {
    auto status=AudioEffect::initialize(host);
    if(status!=kResultOk) return status;
    addAudioInput(STR16("Stereo In"),SpeakerArr::kStereo);
    addAudioOutput(STR16("Stereo Out"),SpeakerArr::kStereo);
    // Sync follows the host's tempo, musical position and transport. Hosts
    // that honor these requirements otherwise leave the fields out.
    processContextRequirements.needTempo().needProjectTimeMusic().needTransportState();
    return kResultOk;
}
tresult Processor::setBusArrangements(SpeakerArrangement* in,int32 ni,SpeakerArrangement* out,int32 no) {
    return ni==1 && no==1 && in && out && *in==SpeakerArr::kStereo && *out==*in ?
        kResultOk : kResultFalse;
}
tresult Processor::setupProcessing(ProcessSetup& setup) {
    if(setup.symbolicSampleSize!=kSample32 || setup.maxSamplesPerBlock<1 ||
       setup.processMode<kRealtime || setup.processMode>kOffline ||
       (setup.sampleRate!=44100 && setup.sampleRate!=48000 && setup.sampleRate!=96000))
        return kResultFalse;
    auto result=AudioEffect::setupProcessing(setup);
    if(result==kResultOk) {
#ifdef __APPLE__
        // Touch only executable instructions. The surrounding segment
        // also contains unrelated globals and inaccessible padding.
        unsigned long bytes=0;
        const volatile auto* text=getsectiondata(&__dso_handle,"__TEXT","__text",&bytes);
        const auto page=getpagesize();
        if(text && page>0)
            for(unsigned long i=0;i<bytes;i+=page) (void)text[i];
#endif
        delay=uint32(std::lround(setup.sampleRate*.004));
        engine.setup(int(setup.sampleRate));
        // Initialize the display and its backing pages before activation.
        publishDisplay(0,0);
    }
    return result;
}
#ifdef __clang__
[[clang::always_inline]]
#endif
inline void Processor::applyPoint(IParamValueQueue& q,int id) {
    auto& scheduler=engine.scheduler;
    int32 offset;
    double value;
    if(q.getPoint(0,offset,value)!=kResultOk || offset!=0 || !std::isfinite(value)) {
        ++scheduler.invalid;
        if(id==10) scheduler.gate=false;
        return;
    }
#ifdef CUMULUS_NATIVE_TRACE
    trace.point(id+100,offset,value);
#endif
    scheduler.apply(session,id,std::clamp(value,0.,1.));
}

// Directly apply one point per lane when there is no ramp to interpolate.
// Validate the shape before reading any point. Multiple points in a lane
// use the general scheduler, including ordered same-offset Trigger edges.
bool Processor::singleFrame(IParameterChanges& changes,int count) {
    auto& scheduler=engine.scheduler;
    scheduler.crossing=false;
    // Iterate only occupied lanes, in the general scheduler's priority order.
    static constexpr auto rank=[] {
        std::array<unsigned,laneCount> index{};
        for(unsigned i=0;i<index.size();++i) index[Scheduler::order[i]]=i;
        return index;
    }();
    IParamValueQueue* lanes[laneCount];
    unsigned occupied=0;
    for(int i=0;i<count;++i) {
        auto q=changes.getParameterData(i);
        if(!q || q->getPointCount()!=1) return false;
        auto id=q->getParameterId();
        if(id<100 || id>lastParameter) return false;
        unsigned iLane=rank[id-100];
        if(occupied&(1u<<iLane)) return false;
        occupied|=1u<<iLane;
        lanes[iLane]=q;
    }
    while(occupied) {
        auto i=std::countr_zero(occupied);
        applyPoint(*lanes[i],Scheduler::order[i]);
        occupied&=occupied-1;
    }
    return true;
}

tresult Processor::process(ProcessData& data) {
#ifdef CUMULUS_EVENT_PROFILE
    auto entry=mach_absolute_time();
    auto row=profile.begin(data.numSamples,data.inputParameterChanges && data.inputParameterChanges->getParameterCount());
    if(row) row->ticks[0]=entry;
#define STAMP(stage) do {if(row) row->ticks[stage]=mach_absolute_time();} while(false)
#else
#define STAMP(stage) ((void)0)
#endif
    if(data.symbolicSampleSize!=kSample32 || data.numSamples<0) return kResultFalse;
    int n=data.numSamples;
    if(n && (data.numInputs!=1 || data.numOutputs!=1 || !data.inputs || !data.outputs ||
             data.inputs[0].numChannels!=2 || data.outputs[0].numChannels!=2 ||
             !data.inputs[0].channelBuffers32 || !data.outputs[0].channelBuffers32))
        return kResultFalse;
    Transport transport;
    if(auto c=data.processContext) {
        transport.tempoValid=c->state&ProcessContext::kTempoValid;
        transport.tempo=c->tempo;
        transport.beatsValid=c->state&ProcessContext::kProjectTimeMusicValid;
        transport.beats=c->projectTimeMusic;
        transport.playing=c->state&ProcessContext::kPlaying;
    }
    engine.transport(transport);
    auto op=exchange.consume();
    if(op) {
        if(*op==Command::Load) applyState();
        else {
            engine.command(*op,session,exchange);
            applied=requested.load();
#ifdef CUMULUS_NATIVE_TRACE
            if(*op==Command::Recall) trace.recall(session.active.values[0],session.active.values[2]);
#endif
        }
    }
    auto changes=data.inputParameterChanges;
    int queues=changes?changes->getParameterCount():0;
    const bool edits=queues!=0;
    // A callback without queues has no points to merge. Never follow a
    // previous host queue after its process call has returned.
    STAMP(1);
    auto& scheduler=engine.scheduler;
    scheduler.frames=n;
    bool immediate=false;
    if(n==1 && queues==1) {
        // Keep sparse automation on the same code path as queued audio.
        auto q=changes->getParameterData(0);
        if(q && q->getPointCount()==1) {
            auto id=q->getParameterId();
            if(id>=100 && id<=lastParameter) {
                immediate=true;
                scheduler.crossing=false;
                applyPoint(*q,id-100);
            }
        }
    } else if(n==1 && queues>1 && queues<=laneCount) immediate=singleFrame(*changes,queues);
    if(edits && !immediate) events(data);
    STAMP(2);
    // A validated single-frame edit has already advanced every lane.
    // Resolve transitions before checking queue capacity, since a change
    // of mode or Freeze can drain the previous jobs.
    if(immediate) {
        STAMP(3);
        engine.hold(session,exchange);
        STAMP(4);
    }
    const bool canQueue=!op && (!edits || immediate) && !session.bypass && engine.fitsQueue(n);
    float inputPeak=op?0:pendingInput,outputPeak=op?0:pendingOutput;
    uint64 silence=3;
    auto renderFrame=[&](int i,bool queued)
#ifdef __clang__
        __attribute__((always_inline))
#endif
    {
        auto input=[&](int c) {
            if(data.inputs[0].silenceFlags&(1ull<<c)) return 0.f;
            auto v=data.inputs[0].channelBuffers32[c][i];
            return std::isfinite(v)?std::clamp(v,-16.f,16.f):0.f;
        };
        Frame source{input(0),input(1)};
        auto output=queued?engine.enqueue(source,session.active):engine.process(source,session);
        inputPeak=std::max({inputPeak,std::abs(source.l),std::abs(source.r)});
        outputPeak=std::max({outputPeak,std::abs(output.l),std::abs(output.r)});
#ifdef CUMULUS_NATIVE_TRACE
        trace.sample(source.l,source.r,output.l,output.r);
#endif
        data.outputs[0].channelBuffers32[0][i]=output.l;
        data.outputs[0].channelBuffers32[1][i]=output.r;
        if(output.l!=0) silence&=~1ull;
        if(output.r!=0) silence&=~2ull;
    };
    // Both plain and edited queued input can use the same small loop.
    // The edited case still publishes the new state and display below.
    if(canQueue) {
        for(int i=0;i<n;++i) {
#ifdef CUMULUS_NATIVE_TRACE
            trace.observe(i,session.active.values[0],session.active.values[2]);
#endif
            renderFrame(i,true);
        }
    } else {
        for(int i=0;i<std::max(1,n);++i) {
            if(edits && !immediate) {
                scheduler.advance(session,i);
                STAMP(3);
                engine.hold(session,exchange);
                STAMP(4);
            }
#ifdef CUMULUS_NATIVE_TRACE
            trace.observe(i,session.active.values[0],session.active.values[2]);
#endif
            if(!n) break;
            renderFrame(i,false);
        }
    }
#ifdef CUMULUS_EVENT_PROFILE
    if(row && !edits) row->ticks[3]=row->ticks[4]=row->ticks[2];
#endif
    STAMP(5);
    if(n) data.outputs[0].silenceFlags=silence;
    if(canQueue && !edits) {
        pendingInput=inputPeak;
        pendingOutput=outputPeak;
#ifdef CUMULUS_NATIVE_TRACE
        trace.block(n,session.bypass);
#endif
        return kResultOk;
    }
    pendingInput=pendingOutput=0;
    // Use calls that service the conversion queue to stage a snapshot.
    // Short queued edits only need to claim the current sealed bank.
    if(n>4 && session.active.mode==3) engine.prepareSpectrum(exchange);
    if((session.active.mode!=3 && engine.syncTiming(session)) || edits) {
        ++session.generation;
        if(immediate && !op) exchange.publishEdit(session);
        else exchange.publish(session);
    }
    STAMP(6);
    publishDisplay(inputPeak,outputPeak);
    started=engine.starts();
    dropped=engine.drops();
    invalid=engine.scheduler.invalid;
    double density=session.active.values[3];
    flags=(session.active.frozen() && !engine.valid()?1:0) | (density>=.47 && density<=.53?2:0);
#ifdef CUMULUS_NATIVE_TRACE
    trace.block(n,session.bypass);
#endif
    STAMP(7);
#undef STAMP
    return kResultOk;
}
}
