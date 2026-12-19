#include "engine/Display.h"
#include "engine/Exchange.h"
#include "host/CallbackGuard.h"
#include <atomic>
#include <cstdlib>
#include <thread>
#include <memory>

using namespace cumulus;
static void require(bool ok) { if (!ok) std::abort(); }

int main() {
    // Reusing a slot must clear metadata that the new mode doesn't set.
    Displays displays;
    for(unsigned i=1;i<=9;++i) {
        displays.publish(std::nullopt,[&](Display& d,bool reuse) {
            require(!reuse);
            d.generation=i;
            if(i%2) { d.captured=i; d.voices[63]=1; d.tap=250; }
        });
        auto snapshot=displays.read();
        require(snapshot.generation==i && snapshot.captured==(i%2?i:0));
        require(snapshot.voices[63]==i%2 && snapshot.tap==(i%2?250:0));
    }
    // Every slot just held a time waveform. Even version zero must
    // refresh all three slots before reuse becomes possible.
    for(unsigned i=0;i<6;++i) {
        displays.publish(0,[&](Display& d,bool reuse) {
            require(reuse==(i>=3));
            if(!reuse) d.bins[511]=.75f;
            d.generation=i;
        });
        auto snapshot=displays.read();
        require(snapshot.generation==i && snapshot.bins[511]==.75f);
        require(snapshot.voices[63]==0 && snapshot.tap==0);
    }
    auto first = std::make_unique<Exchange>();
    // Single-point publication must fall back when a save pins the
    // previous slot, and transfer exactly one bank reference per owner.
    {
        auto pool=std::make_unique<Exchange>();
        Session s;
        auto held=pool->acquire();
        require(bool(held));
        pool->seal(*held);
        s.active.held=held;
        require(pool->publishEdit(s));
        auto hold=pool->pin();
        s.active.values[0]=.75;
        require(pool->publishEdit(s));
        require(hold->active.values[0]==.2 && pool->pin()->active.values[0]==.75);
        pool->forget(s.active);
        s.active.held.reset();
        require(pool->publishEdit(s));
        require(!pool->pin()->active.held && !pool->read(*hold->active.held).empty());
        hold.release();
        for(unsigned i=0;i<8;++i) require(bool(pool->acquire()));
    }
    auto second = std::make_unique<Exchange>();
    require(first->reserve(Command::Reset));
    require(!first->reserve(Command::Reset));
    require(second->reserve(Command::Reset));
    {
        CallbackGuard guard;
        require(first->consume()==Command::Reset);
        require(!first->consume());
        require(!guard.violations());
    }
    require(first->reserve(Command::Reset));
    require(second->consume()==Command::Reset);
    // Stall the display reader and retain a generation while the writer advances.
    auto pinned = first->pin();
    const auto initial = pinned->generation;
    std::atomic<bool> done{};
    std::thread producer([&] {
        CallbackGuard guard;
        for (unsigned i=1; i<=100000; ++i) {
            Session s{};
            s.generation=initial+i;
            s.bypass=bool(s.generation&1);
            first->publish(s);
            first->display(s.generation);
        }
        require(!guard.violations());
        done.store(true);
    });
    while (!done.load()) require(pinned->generation==initial);
    producer.join();
    require(first->latestDisplay()==initial+100000);
    require(second->latestDisplay()==0);
    pinned.release();
    auto snapshot=first->pin();
    require(snapshot->generation==initial+100000);
    require(snapshot->bypass==bool(snapshot->generation&1));
    snapshot.release();
    done=false;
    std::thread writer([&] {
        CallbackGuard guard;
        for(unsigned i=1;i<=100000;++i) {
            Session s;
            s.generation=i;
            s.bypass=bool(i&1);
            require(first->publish(s));
        }
        require(!guard.violations());
        done=true;
    });
    while(!done) {
        auto current=first->pin();
        require(current->bypass==bool(current->generation&1));
    }
    writer.join();
#ifndef _WIN32
    // Windows probes redirect imports at link time, which clashes with the
    // heap use here. callback_traps (guard_test) covers detection there.
    for (auto operation : {Trap::Allocate, Trap::Free, Trap::Lock, Trap::Wait,
                           Trap::File, Trap::Network, Trap::Log, Trap::LazyInit})
        require(CallbackGuard::detects(operation));
#endif
}
