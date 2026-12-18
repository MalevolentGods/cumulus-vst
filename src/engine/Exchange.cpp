#include "Exchange.h"
#include <cstring>

namespace cumulus {
Exchange::Exchange() noexcept {
    slots[0].refs=1;
    for(auto& bank:storage) {
        volatile std::byte* p=bank.bytes.data();
        for(size_t i=0;i<bank.bytes.size();i+=4096) p[i]=std::byte{};
        p[bank.bytes.size()-1]=std::byte{};
    }
}

std::optional<Capture> Exchange::acquire() noexcept {
    for(uint8_t i=0;i<banks.size();++i) {
        auto& b=banks[i];
        unsigned zero=0;
        if(!b.refs.compare_exchange_strong(zero,1)) continue;
        b.sealed=false;
        return Capture{i,++b.generation};
    }
    return {};
}

std::span<std::byte> Exchange::writable(Capture c) noexcept {
    auto& b=banks[c.bank];
    if(b.generation!=c.generation || b.refs!=1 || b.sealed) return {};
    return storage[c.bank].bytes;
}

void Exchange::seal(Capture c) noexcept {
    if(!writable(c).empty()) banks[c.bank].sealed=true;
}

std::span<const std::byte> Exchange::read(Capture c) const noexcept {
    auto& b=banks[c.bank];
    if(!b.sealed || b.generation!=c.generation || !b.refs) return {};
    return storage[c.bank].bytes;
}

std::optional<Capture> Exchange::detach(Capture c,size_t size) noexcept {
    auto src=read(c);
    if(src.empty() || size>src.size()) return {};
    auto dest=acquire();
    if(!dest) return {};
    std::memcpy(writable(*dest).data(),src.data(),size);
    c.bank=dest->bank;
    c.generation=dest->generation;
    return c;
}

void Exchange::retain(const Sound& s) noexcept {
    if(s.held) ++banks[s.held->bank].refs;
}
void Exchange::forget(const Sound& s) noexcept {
    if(s.held) release(*s.held);
}

// The caller owns one slot reference. Copy the descriptors before decrementing
// so the final releaser never reads a slot after it becomes available.
void Exchange::drop(unsigned i) noexcept {
    auto& slot=slots[i];
    Session old=slot.data;
    if(slot.refs.fetch_sub(1)==1) {
        forget(old.active);
        if(old.point) forget(*old.point);
    }
}

bool Exchange::publish(const Session& s) noexcept {
    if((s.active.held && read(*s.active.held).empty()) ||
       (s.point && s.point->held && read(*s.point->held).empty())) return false;
    for(unsigned i=0;i<slots.size();++i) {
        auto& slot=slots[i];
        unsigned zero=0;
        if(!slot.refs.compare_exchange_strong(zero,~0u)) continue;
        retain(s.active);
        if(s.point) retain(*s.point);
        slot.data=s;
        slot.refs=1;
        drop(current.exchange(i));
        return true;
    }
    return false;
}

// One serialized non-audio reader. A stale slot can be reused while acquiring
// the pin. Recheck publication before touching its non-atomic payload.
Exchange::Pin Exchange::pin() noexcept {
    for(;;) {
        auto i=current.load();
        auto& slot=slots[i];
        unsigned count=slot.refs.load();
        if(!count || count==~0u || !slot.refs.compare_exchange_strong(count,count+1)) continue;
        if(i==current.load()) return Pin(this,i);
        drop(i);
    }
}

bool Exchange::reserve(Command c) noexcept {
    unsigned empty=0;
    return c!=Command::None && pending.compare_exchange_strong(empty,unsigned(c));
}

std::optional<Command> Exchange::consume() noexcept {
    if(!pending.load(std::memory_order_acquire)) return {};
    auto c=Command(pending.exchange(0));
    if(c==Command::None) return {};
    return c;
}

void Exchange::display(uint64_t generation) noexcept {
    unsigned next=(latest.load()+1)%3;
    displays[next]=generation;
    latest=next;
}
}
