#include "Engine.h"
namespace cumulus {
void Engine::restore(const Sound& sound, Exchange& exchange) {
    discardSpectrum(exchange);
    clear();
    scheduler={};
    runtime.reset(1,sound.quality);
    pristine=!sound.held;
    mode=sound.mode;
    cleared=0;
    runtime.changeMode(mode);
    if(sound.held) {
        auto c=*sound.held;
        if(sound.mode==3) runtime.restoreSpectrum(exchange.read(c).data(),c.validMask,c.pendingSpectrum);
        else runtime.restoreCapture(exchange.read(c),c.head,c.frames);
        runtime.restoreTiming(c.tap,c.sweep);
        scheduler.frozen=true;
    }
}
void Engine::command(Command op,Session& s,Exchange& exchange) {
    if(op==Command::Reset) {
        reset(s,exchange);
        return;
    }
    drain();
    syncTiming(s);
    if(op>=Command::Stereo && op<=Command::ReducedMono) {
        unsigned next=unsigned(op)-unsigned(Command::Stereo);
        if(s.active.quality==next) return;
        exchange.forget(s.active);
        s.active.held.reset();
        s.active.quality=uint8_t(next);
        restore(s.active,exchange);
        cleared=2;
        ++clearSequence;
    } else if(op==Command::Mark) {
        exchange.retain(s.active);
        if(s.point) exchange.forget(*s.point);
        s.point=s.active;
    } else if(op==Command::Recall && s.point) {
        auto& target=*s.point;
        bool compatible=s.active.quality==target.quality && (s.active.mode==3)==(target.mode==3);
        exchange.retain(target);
        exchange.forget(s.active);
        s.active=target;
        if(target.frozen() || !compatible) restore(target,exchange);
        else {
            mode=target.mode;
            runtime.changeMode(mode);
            scheduler={};
            pending={};
        }
        scheduler.handoff.fill(true);
    } else return;
    ++s.generation;
    exchange.publish(s);
}
}
