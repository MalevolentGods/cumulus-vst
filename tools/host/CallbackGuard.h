#pragma once
namespace cumulus {
enum class Trap { Allocate, Free, Lock, Wait, File, Network, Log, LazyInit };
class CallbackGuard {
    unsigned mask = 0;
    CallbackGuard* previous;
    static CallbackGuard*& current() noexcept;
public:
    CallbackGuard() noexcept : previous(current()) { current()=this; }
    ~CallbackGuard() { current()=previous; }
    CallbackGuard(const CallbackGuard&)=delete;
    unsigned violations() const { return mask; }
    static void record(Trap op) noexcept {
        if (auto active=current()) active->mask |= 1u<<unsigned(op);
    }
    static bool detects(Trap op);
};
}
