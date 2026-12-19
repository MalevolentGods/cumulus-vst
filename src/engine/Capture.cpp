#include "dsp/Clouds.h"
#include <cstring>
namespace cumulus {
void Runtime::Impl::record(bool frozen) {
    const auto& q=qualities[quality];
    for(unsigned c=0;c<q.channels;++c) {
        float channel[32];
        for(unsigned i=0;i<q.framesPerMs;++i) channel[i]=c?input[i].r:input[i].l;
        if(q.reduced()) compact[c].WriteFade(channel,16,1,!frozen);
        else ring[c].WriteFade(channel,32,1,!frozen);
    }
    if(!frozen) {
        extent=std::min(q.capacity,extent+q.framesPerMs);
        unsigned head=q.reduced()?compact[0].head():ring[0].head();
        for(unsigned i=0;i<q.framesPerMs;++i) updatePeak((head+q.capacity-q.framesPerMs+i)%q.capacity);
    }
}
void Runtime::saveCapture(std::byte* dest) const {
    auto q=qualities[impl->quality];
    for(unsigned c=0;c<q.channels;++c) {
        const void* source=q.reduced()?static_cast<void*>(impl->encoded[c]):static_cast<void*>(impl->storage[c]);
        std::memcpy(dest+c*q.channelBytes(),source,q.channelBytes());
    }
}
bool Runtime::restoreCapture(std::span<const std::byte> bank,unsigned head,unsigned frames) {
    auto q=qualities[impl->quality];
    if(bank.size()!=bankBytes || head>=q.capacity || frames>q.capacity) return false;
    for(unsigned c=0;c<q.channels;++c) {
        auto restore=[&](auto* samples,auto& buffer,int silence) {
            std::memcpy(samples,bank.data()+c*q.channelBytes(),q.channelBytes());
            for(unsigned i=0;i<q.capacity-frames;++i) samples[(head+i)%q.capacity]=silence;
            std::copy_n(samples,8,samples+q.capacity);
            buffer.Resync(head);
        };
        if(q.reduced()) restore(impl->encoded[c],impl->compact[c],127);
        else restore(impl->storage[c],impl->ring[c],0);
    }
    impl->extent=frames;
    for(unsigned i=0;i<q.capacity;++i) impl->updatePeak(i);
    return true;
}
bool Runtime::guardsValid() const {
    auto q=qualities[impl->quality];
    for(unsigned c=0;c<q.channels;++c) {
        auto equal=[&](auto* p){return std::equal(p,p+8,p+q.capacity);};
        if(!(q.reduced()?equal(impl->encoded[c]):equal(impl->storage[c]))) return false;
    }
    return true;
}
}
