#pragma once
#include "Clock.h"
#include "Display.h"
#include "Scheduler.h"
#include "Exchange.h"
#include "Motion.h"
namespace cumulus {
class Engine {
    Runtime runtime;
    unsigned mode{};
    std::optional<Capture> prepared;
    uint64_t preparedRevision{};
    void discardSpectrum(Exchange&);
    Clock clock;
    Presses pending{},steps{};
    BeatGrid grid;
    // One host frame of the Sync grid: true when a Granular step begins.
    bool beat(const Sound& s) {
        return grid.next(s.sync && s.mode==0?gridStep(s.values[3]):0);
    }
    struct Dry {Frame sample; float blend; bool bypass;};
    Dry dry[384]{};
    Frame ready[384]{};
    // The render path only needs the Freeze bit, never the capture handle.
    struct Job {Frame input; RenderControls sound; unsigned presses; int slot; bool gate,frozen,beat;};
    Job jobs[4];
    bool pristine=true;
    int head=0,delay=192,rate=48000,attack=0;
    unsigned queued=0,front=0;
    Frame takeOutput() {
        auto output=ready[head];
        if(++head==delay) head=0;
        return output;
    }
    void finish(int destination,Frame wet);
    void service(Frame,const RenderControls&,unsigned,int,bool,bool,bool);
    void service(const Job& j) {
        service(j.input,j.sound,j.presses,j.slot,j.gate,j.frozen,j.beat);
    }
    void drain();
    void transition(Session&,Exchange&);
    void clear();
public:
    Scheduler scheduler;
    unsigned cleared{};
    uint64_t clearSequence{};
    uint64_t spectrumDisplayVersion() const {return runtime.spectrumDisplayVersion();}
    void describe(Display& d,bool reuseBins=false) {
        runtime.describe(d,reuseBins);
        d.cleared=cleared;
        d.clearSequence=clearSequence;
        d.triggers=scheduler.triggers;
        d.gate=scheduler.gate;
    }
    void setup(int rate);
    // Once per callback, before its frames.
    void transport(const Transport& t) {
        grid.begin(t,rate);
        runtime.tempo(safeTempo(t));
    }
    void restore(const Sound&,Exchange&);
    void command(Command,Session&,Exchange&);
    void reset(Session&,Exchange&);
    void hold(Session& s,Exchange& exchange) {
        // Before any input, the readers and filters already have their
        // reset values. The first render selects the requested voice.
        if(pristine && scheduler.crossing && !prepared && !s.active.held) {
            mode=s.active.mode;
            cleared=1;
            ++clearSequence;
            scheduler.crossing=false;
        }
        // A simple release doesn't need to enter the capture and reset
        // path. Resolve queued samples with their old controls first.
        if(!scheduler.crossing && mode==s.active.mode) {
            if(scheduler.frozen==s.active.frozen()) return;
            if(!scheduler.frozen && !queued) {
                exchange.release(*s.active.held);
                s.active.held.reset();
                return;
            }
        }
        transition(s,exchange);
    }
    bool prepareSpectrum(Exchange&);
    bool syncTiming(Session&);
    Frame process(Frame,const Session&);
    // Only for enabled input when a free job is guaranteed. Capture
    // controls now but write the dry delay in service order.
    Frame enqueue(Frame input,const Sound& sound) {
        pristine=false;
        jobs[(front+queued++)%4]={input,sound,scheduler.presses,head,scheduler.gate,sound.frozen(),beat(sound)};
        scheduler.presses=0;
        return takeOutput();
    }
    bool fitsQueue(unsigned frames) const {return frames && queued+frames<=4;}
    uint64_t starts() const {return runtime.starts();}
    uint64_t drops() const {return runtime.drops();}
    unsigned valid() const {return runtime.valid();}
};
}
