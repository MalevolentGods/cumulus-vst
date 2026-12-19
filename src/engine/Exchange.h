#pragma once
#include "Session.h"
#include "Quality.h"
#include <atomic>
#include <span>
#include <utility>

namespace cumulus {
enum class Command : unsigned { None, Reset, Mark, Recall, Load, Stereo, Mono, ReducedStereo, ReducedMono };
static_assert(std::atomic<unsigned>::is_always_lock_free &&
              std::atomic<uint64_t>::is_always_lock_free);

class Exchange {
    struct Bank {
        std::atomic<unsigned> refs{};
        std::atomic<uint64_t> generation{};
        std::atomic<bool> sealed{};
    };
    struct Storage {
        alignas(64) std::array<std::byte,bankBytes> bytes{};
    };
    struct Slot {
        std::atomic<unsigned> refs{};
        Session data;
    };
    // Keep the reference counters near the session slots. Transferring
    // ownership should not visit pages in the sample payloads.
    std::atomic<unsigned> current{}, pending{};
    std::array<Bank,8> banks;
    std::array<Slot,3> slots;
    std::array<std::atomic<uint64_t>,3> displays{};
    std::atomic<unsigned> latest{};
    std::array<Storage,8> storage;
    void drop(unsigned) noexcept;
public:
    void retain(const Sound&) noexcept;
    void forget(const Sound&) noexcept;
    Exchange() noexcept;
    class Pin {
        friend class Exchange;
        Exchange* owner;
        unsigned index;
        Pin(Exchange* e,unsigned i):owner(e),index(i){}
    public:
        Pin(const Pin&)=delete;
        Pin(Pin&& p) noexcept:owner(std::exchange(p.owner,nullptr)),index(p.index){}
        ~Pin(){ release(); }
        void release(){ if(auto e=std::exchange(owner,nullptr)) e->drop(index); }
        const Session* operator->() const { return &owner->slots[index].data; }
    };
    Pin pin() noexcept;
    bool publish(const Session&) noexcept;
    // Automation can change the active sound and bypass but never the point.
    // Claim exclusive access only if the publication owns the sole
    // reference. A concurrent reader always keeps its original snapshot.
    bool publishEdit(const Session& s) noexcept {
        auto& slot=slots[current.load()];
        unsigned sole=1;
        if(!slot.refs.compare_exchange_strong(sole,~0u)) return publish(s);
        auto& old=slot.data.active;
        if(s.active.held && (!old.held || old.held->bank!=s.active.held->bank)) {
            if(read(*s.active.held).empty()) {
                slot.refs=1;
                return false;
            }
            ++banks[s.active.held->bank].refs;
        }
        if(old.held && (!s.active.held || old.held->bank!=s.active.held->bank)) release(*old.held);
        old=s.active;
        slot.data.bypass=s.bypass;
        slot.data.generation=s.generation;
        slot.data.recovery=s.recovery;
        slot.refs=1;
        return true;
    }
    bool reserve(Command) noexcept;
    std::optional<Command> consume() noexcept;
    void display(uint64_t generation) noexcept;
    uint64_t latestDisplay() const noexcept { return displays[latest.load()].load(); }
    std::optional<Capture> acquire() noexcept;
    void seal(Capture) noexcept;
    void release(Capture c) noexcept {
        auto& b=banks[c.bank];
        if(b.generation==c.generation) --b.refs;
    }
    std::span<std::byte> writable(Capture) noexcept;
    std::span<const std::byte> read(Capture) const noexcept;
    std::optional<Capture> detach(Capture,size_t) noexcept;
};
}
