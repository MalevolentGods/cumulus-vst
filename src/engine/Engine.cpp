#include "Engine.h"
#include <cassert>
namespace cumulus {
void Engine::clear() {
    head=attack=0;
    queued=front=0;
    pending=steps={};
    std::fill_n(dry,384,Dry{});
    std::fill_n(ready,384,Frame{});
    clock.clear();
}
void Engine::setup(int rate) {
    // Finish short fragments at their original rate before rebuilding the
    // conversion filters. Held material and learned timing live in Runtime.
    drain();
    this->rate=rate;
    delay=int(std::lround(rate*.004));
    prepareMix();
    clock.setup(rate);
    assert(clock.padding()>4 && clock.padding()<delay);
    clear();
}
void Engine::reset(Session& s,Exchange& exchange) {
    discardSpectrum(exchange);
    if(s.active.held) exchange.release(*s.active.held);
    s.active=Sound{};
    scheduler={};
    mode=cleared=0;
    runtime.reset();
    grid.reset();
    pristine=true;
    clear();
    ++s.generation;
    exchange.publish(s);
}
void Engine::transition(Session& s,Exchange& exchange) {
    if(scheduler.crossing || mode!=s.active.mode) {
        drain();
        if(scheduler.crossing || (mode==3)!=(s.active.mode==3)) {
            discardSpectrum(exchange);
            if(s.active.held) exchange.release(*s.active.held);
            s.active.held.reset();
            // A fresh insertion has no audio, reader or converter history.
            if(!pristine) {
                runtime.reset(1,s.active.quality);
                clear();
                pristine=true;
            }
            cleared=1;
            ++clearSequence;
            scheduler.crossing=false;
        }
        mode=s.active.mode;
        if(!pristine) runtime.changeMode(mode);
    }
    if(scheduler.frozen==s.active.frozen()) return;
    drain();
    if(!scheduler.frozen) {
        exchange.release(*s.active.held);
        s.active.held.reset();
        return;
    }
    if(prepared) {
        // Draining a queued sample can start another hop. Never publish
        // the preceding bank if that happened.
        if(preparedRevision==runtime.spectrumRevision()) {
            s.active.held=std::exchange(prepared,std::nullopt);
            return;
        }
        discardSpectrum(exchange);
    }
    auto bank=exchange.acquire();
    if(!bank) {
        scheduler.frozen=false;
        s.recovery=Recovery::Busy;
        return;
    }
    if(s.active.mode==3) {
        bank->pendingSpectrum=runtime.saveSpectrum(exchange.writable(*bank).data());
        bank->validMask=runtime.mask();
    } else {
        runtime.saveCapture(exchange.writable(*bank).data());
        bank->head=runtime.head();
        bank->frames=runtime.valid();
    }
    exchange.seal(*bank);
    s.active.held=bank;
    syncTiming(s);
}
void Engine::discardSpectrum(Exchange& exchange) {
    if(prepared) exchange.release(*prepared);
    prepared.reset();
}
bool Engine::prepareSpectrum(Exchange& exchange) {
    if(mode!=3 || scheduler.frozen) return false;
    // A pending job and its completed plane have the same encoded state.
    // Reuse the sealed snapshot until the next hop or destructive change.
    auto revision=runtime.spectrumRevision();
    if(prepared && preparedRevision==revision) return true;
    discardSpectrum(exchange);
    prepared=exchange.acquire();
    if(!prepared) return false; // Freeze can still capture synchronously.
    preparedRevision=revision;
    prepared->pendingSpectrum=runtime.saveSpectrum(exchange.writable(*prepared).data());
    prepared->validMask=runtime.mask();
    exchange.seal(*prepared);
    return true;
}
bool Engine::syncTiming(Session& s) {
    if(!s.active.held) return false;
    auto t=runtime.timing();
    auto& capture=*s.active.held;
    bool changed=capture.tap!=t.tap || capture.sweep!=t.sweep;
    capture.tap=t.tap;
    capture.sweep=uint16_t(t.sweep);
    return changed;
}

// The dry sample and its original blend are already stored at this
// destination. Even the oldest queued job finishes before that slot
// reaches the output head. No extra buffering or lookahead is required.
void Engine::finish(int destination,Frame wet) {
    const auto& original=dry[destination];
    if(original.bypass || original.blend==0) ready[destination]=original.sample;
    else ready[destination]={mix(original.sample.l,wet.l,original.blend),
                             mix(original.sample.r,wet.r,original.blend)};
}
void Engine::service(Frame input,const RenderControls& sound,unsigned triggers,int slot,
                     bool gate,bool frozen,bool beat) {
    // Apply the insertion ramp in enabled sample order, even if this
    // input waited in the queue across a control or bypass transition.
    float blend=float(sound.values[5]);
    if(attack*1000<rate) {
        blend*=std::min(1.f,1.f/32+1000.f*attack/rate);
        ++attack;
    }
    dry[slot]={input,blend,false};
    // Pace the worker at the core rate even for 96 kHz hosts. The
    // 1024-frame window is measured in core ticks, not host frames.
    if(sound.mode==3 && clock.coreTick()) runtime.serviceSpectrum();
    auto& presses=pending[clock.offset()];
    presses=uint8_t(std::min(255u,presses+triggers));
    if(beat) {
        auto& step=steps[clock.offset()];
        step=uint8_t(std::min(255,step+1));
    }
    auto processed=clock.step(input,[&](const Pcm* in, Frame* result){
        runtime.render(in,nullptr,result,sound,frozen,pending,gate,true,sound.sync?&steps:nullptr);
        pending=steps={};
    });
    finish((slot+clock.padding())%delay,processed);
}
void Engine::drain() {
    while(queued) {
        service(jobs[front]);
        front=(front+1)%4;
        --queued;
    }
}
Frame Engine::process(Frame input,const Session& s) {
    pristine=false;
    if(!s.bypass && scheduler.frames<=4) {
        if(queued==4) {
            service(jobs[front]);
            front=(front+1)%4;
            --queued;
        }
        return enqueue(input,s.active);
    }
    drain();
    if(s.bypass) {
        grid.next(0);
        dry[head]={input,0,true};
        finish((head+clock.padding())%delay,{});
    } else {
        service(input,s.active,scheduler.presses,head,scheduler.gate,s.active.frozen(),beat(s.active));
        scheduler.presses=0;
    }
    return takeOutput();
}
}
