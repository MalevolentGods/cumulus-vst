#include "Plugin.h"
#include "engine/StateCodec.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include <cstring>

namespace cumulus {
static std::optional<Session> load(IBStream* stream,Exchange& pool) {
    if(!stream) return {};
    std::vector<uint8_t> data;
    std::array<uint8_t,4096> chunk;
    while(data.size()<=maxStateBytes) {
        int32 n=0;
        auto rc=stream->read(chunk.data(),int32(chunk.size()),&n);
        if(n<0 || size_t(n)>chunk.size() || data.size()+n>maxStateBytes) return {};
        if(rc!=kResultOk && rc!=kResultFalse) return {};
        if(!n) break;
        data.insert(data.end(),chunk.begin(),chunk.begin()+n);
    }
    return decodeState(data,pool);
}
tresult Processor::getState(IBStream* stream) {
    if(!stream) return kInvalidArgument;
    std::vector<uint8_t> bytes;
    {
        std::lock_guard lock(stateReaders);
        auto snapshot=exchange.pin();
        bytes=encodeState(*snapshot.operator->(),exchange);
    }
    int32 count=0;
    return !bytes.empty() && stream->write(bytes.data(),int32(bytes.size()),&count)==kResultOk &&
        count==int32(bytes.size()) ? kResultOk : kResultFalse;
}
void Processor::applyState() {
    releaseSession(session,exchange);
    incoming.generation=session.generation+1;
    session=incoming;
    engine.restore(session.active,exchange);
    exchange.publish(session);
    loading=false;
}
tresult Processor::setState(IBStream* stream) {
    if(loading.exchange(true)) return kResultFalse;
    auto next=load(stream,exchange);
    if(!next) {recovery=true; loading=false; return kResultFalse;}
    incoming=*next;
    if(!running) {
        applyState();
        publishDisplay(0,0);
    } else if(!exchange.reserve(Command::Load)) {
        releaseSession(incoming,exchange);
        loading=false;
        return kResultFalse;
    }
    return kResultOk;
}
tresult Processor::setProcessing(TBool active) {
    running=active;
    if(!active) {
        if(auto op=exchange.consume()) {
            if(*op==Command::Load) applyState();
            else {
                engine.command(*op,session,exchange);
                applied=requested.load();
            }
            publishDisplay(0,0);
        }
    }
    return kResultOk;
}
tresult Controller::setComponentState(IBStream* stream) {
    auto pool=std::make_unique<Exchange>();
    auto s=load(stream,*pool);
    if(!s) return kResultFalse;
    for(int i=0;i<9;++i) setParamNormalized(100+i,s->active.values[i]);
    setParamNormalized(109,s->active.frozen());
    setParamNormalized(110,0);
    setParamNormalized(111,s->active.mode/3.);
    setParamNormalized(112,s->bypass);
    setParamNormalized(113,s->active.sync);
    for(int i=0;i<3;++i) setParamNormalized(114+i,s->active.scatter[i]);
    setParamNormalized(117,s->active.tape);
    setParamNormalized(118,s->active.boost);
    setParamNormalized(119,s->active.envelope);
    return kResultOk;
}
void Processor::publishDisplay(float input,float output) {
    std::optional<uint64_t> spectrum;
    if(session.active.mode==3) spectrum=engine.spectrumDisplayVersion();
    displays.publish(spectrum,[&](Display& d,bool reuseBins) {
        d.generation=session.generation;
        d.applied=applied;
        d.values=session.active.values;
        d.scatter=session.active.scatter;
        d.sync=session.active.sync;
        d.tape=session.active.tape;
        d.boost=session.active.boost;
        d.envelope=session.active.envelope;
        d.mode=session.active.mode;
        d.quality=session.active.quality;
        d.bypass=session.bypass;
        d.point=session.point.has_value();
        d.frozen=session.active.frozen();
        d.captured=d.marked=0;
        if(d.frozen) d.captured=session.active.held->generation*8+session.active.held->bank;
        if(d.point && session.point->held)
            d.marked=session.point->held->generation*8+session.point->held->bank;
        d.invalid=engine.scheduler.invalid>0;
        d.input=input;
        d.output=output;
        engine.describe(d,reuseBins);
    });
}
const Display& Controller::poll() {
    auto msg=owned(allocateMessage());
    if(msg && msg->getAttributes()) {
        msg->setMessageID("CMLS/1/display");
        msg->getAttributes()->setInt("sequence",++sequence);
        sendMessage(msg);
    }
    return last;
}
bool Controller::request(const char* operation,int quality) {
    failure="Busy. Wait for the current change.";
    if(waiting) return false;
    failure="Command unavailable";
    auto msg=owned(allocateMessage());
    if(!msg || !msg->getAttributes()) return false;
    msg->setMessageID(operation);
    if(quality>=0) msg->getAttributes()->setInt("quality",quality);
    msg->getAttributes()->setInt("sequence",++sequence);
    msg->getAttributes()->setInt("generation",last.generation);
    msg->getAttributes()->setInt("held",last.captured);
    msg->getAttributes()->setInt("mode",last.mode);
    if(sendMessage(msg)!=kResultOk) {
        int64 n;
        auto attr=msg->getAttributes();
        if(attr->getInt("busy",n)==kResultOk) failure="Busy. Try again.";
        if(attr->getInt("empty",n)==kResultOk) failure="Mark a sound before recalling.";
        if(attr->getInt("stale",n)==kResultOk) failure="Capture changed. Try again.";
        if(attr->getInt("invalid",n)==kResultOk) failure="Invalid request.";
        return false;
    }
    if(!std::strcmp(operation,"CMLS/1/ack")) return true;
    marking=!std::strcmp(operation,"CMLS/1/mark");
    waiting=sequence;
    return true;
}
bool Controller::probe() {
    auto msg=owned(allocateMessage());
    if(!msg || !msg->getAttributes()) return false;
    msg->setMessageID("CMLS/1/ping");
    msg->getAttributes()->setInt("sequence",++sequence);
    return sendMessage(msg)==kResultOk && echoed==sequence;
}
tresult Controller::notify(IMessage* msg) {
    if(!msg || !msg->getMessageID()) return kInvalidArgument;
    if(!std::strcmp(msg->getMessageID(),"CMLS/1/probe")) return probe()?kResultOk:kResultFalse;
    if(!std::strcmp(msg->getMessageID(),"CMLS/1/snapshot")) {
        const void* data=nullptr;
        uint32 bytes=0;
        int64 seq;
        auto attr=msg->getAttributes();
        if(!attr || attr->getInt("sequence",seq)!=kResultOk || seq!=sequence ||
           attr->getBinary("display",data,bytes)!=kResultOk || !data || bytes!=sizeof(Display)) return kResultFalse;
        auto previousClear=last.clearSequence;
        std::memcpy(&last,data,bytes);
        if(previousClear!=last.clearSequence && !last.frozen) setParamNormalized(109,0);
        if(waiting && last.applied==uint64(waiting)) {
            waiting=0;
            if(marking) setDirty(true);
            else synchronize(last);
        }
        return kResultOk;
    }
    if(std::strcmp(msg->getMessageID(),"CMLS/1/pong")) return EditController::notify(msg);
    int64 value;
    if(!msg->getAttributes() || msg->getAttributes()->getInt("sequence",value)!=kResultOk ||
       value!=sequence) return kResultFalse;
    echoed=value;
    return kResultOk;
}
tresult Processor::notify(IMessage* msg) {
    if(!msg || !msg->getMessageID()) return kInvalidArgument;
    auto id=msg->getMessageID();
    auto attr=msg->getAttributes();
    if(!attr) return kInvalidArgument;
    auto d=displays.read();
    d.recovery=recovery;
    if(dismissed==d.clearSequence) d.cleared=0;
    if(!std::strcmp(id,"CMLS/1/display")) {
        int64 seq;
        auto reply=owned(allocateMessage());
        if(!reply || !reply->getAttributes() || attr->getInt("sequence",seq)!=kResultOk) return kResultFalse;
        reply->setMessageID("CMLS/1/snapshot");
        reply->getAttributes()->setInt("sequence",seq);
        reply->getAttributes()->setBinary("display",&d,sizeof d);
        return sendMessage(reply);
    }
    if(!std::strcmp(id,"CMLS/1/ack")) {recovery=false; dismissed=d.clearSequence; return kResultOk;}
    Command op=Command::None;
    if(!std::strcmp(id,"CMLS/1/reset")) op=Command::Reset;
    if(!std::strcmp(id,"CMLS/1/mark")) op=Command::Mark;
    if(!std::strcmp(id,"CMLS/1/recall")) op=Command::Recall;
    if(!std::strcmp(id,"CMLS/1/quality")) {
        int64 quality;
        if(attr->getInt("quality",quality)!=kResultOk || quality<0 || quality>3) {
            attr->setInt("invalid",1);
            return kResultFalse;
        }
        op=Command(unsigned(Command::Stereo)+unsigned(quality));
    }
    if(op!=Command::None) {
        int64 seq=0,gen=0,held=0,mode=0;
        auto reject=[attr](const char* reason){attr->setString("reason",STR16("Rejected")); attr->setInt(reason,1); return kResultFalse;};
        if(op==Command::Recall && !d.point) return reject("empty");
        if(attr->getInt("sequence",seq)==kResultOk) {
            if(seq<=requested || attr->getInt("generation",gen)!=kResultOk) return reject("invalid");
            if(attr->getInt("held",held)==kResultOk && attr->getInt("mode",mode)==kResultOk) {
                if(held!=int64(d.captured) || mode!=d.mode) return reject("stale");
            } else if(gen!=int64(d.generation)) return reject("stale");
        } else if(op!=Command::Reset) return reject("invalid");
        if(requested!=int64(d.applied) || loading) return reject("busy");
        auto old=requested.load();
        requested=seq;
        if(!exchange.reserve(op)) {requested=old; return reject("busy");}
        if(!running) setProcessing(false);
        return kResultOk;
    }
    if(!std::strcmp(msg->getMessageID(),"CMLS/1/status")) {
        auto attr=msg->getAttributes();
        if(!attr) return kInvalidArgument;
        attr->setInt("generation",d.generation);
        attr->setInt("cleared",d.cleared);
        attr->setInt("gate",d.gate);
        attr->setInt("triggers",d.triggers);
        attr->setInt("mode",d.mode);
        attr->setInt("quality",d.quality);
        attr->setInt("tap",d.tap);
        attr->setInt("sweep",d.sweep);
        attr->setInt("position",std::lround(1e6*d.values[0]));
        attr->setInt("pitch",std::lround(1e6*d.values[2]));
        attr->setInt("point",d.point);
        attr->setInt("frozen",d.frozen);
        attr->setInt("recovery",d.recovery);
        attr->setInt("duration",std::lround(d.duration));
        attr->setInt("selection",std::lround(d.start*d.capacity));
        attr->setInt("valid",d.valid);
        attr->setInt("head",d.head);
        attr->setInt("voices",d.count);
        attr->setInt("bins",std::count_if(d.bins.begin(),d.bins.end(),[](float v){return v>.01f;}));
        attr->setInt("starts",started.load());
        attr->setInt("drops",dropped.load());
        attr->setInt("invalid",invalid.load());
        auto state=flags.load();
        attr->setInt("empty",state&1);
        attr->setInt("center",(state>>1)&1);
        return kResultOk;
    }
    if(std::strcmp(msg->getMessageID(),"CMLS/1/ping")) return AudioEffect::notify(msg);
    int64 value;
    auto reply=owned(allocateMessage());
    if(!msg->getAttributes() || msg->getAttributes()->getInt("sequence",value)!=kResultOk ||
       !reply || !reply->getAttributes()) return kResultFalse;
    reply->setMessageID("CMLS/1/pong");
    reply->getAttributes()->setInt("sequence",value);
    auto status=sendMessage(reply);
#ifdef CUMULUS_NATIVE_TRACE
    if(status==kResultOk) ++trace.echoes;
#endif
    return status;
}
}
