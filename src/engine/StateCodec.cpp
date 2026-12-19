#include "StateCodec.h"
#include "SpectralBounds.h"
#include "Quality.h"
#include "Runtime.h"
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
#endif
#include <bit>
#include <cstring>
#include <cmath>

namespace cumulus {
static_assert(std::endian::native==std::endian::little);
namespace {
uint32_t crc(std::span<const uint8_t> bytes) {
    uint32_t value=~0u;
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
    // ISO-HDLC, not CRC32C. The wire format and target are little endian.
    while(bytes.size()>=8) {
        uint64_t word;
        std::memcpy(&word,bytes.data(),sizeof word);
        value=__crc32d(value,word);
        bytes=bytes.subspan(8);
    }
    for(auto byte:bytes) value=__crc32b(value,byte);
#else
    for(auto byte:bytes) {
        value^=byte;
        for(int bit=0;bit<8;++bit) value=(value>>1)^((value&1)?0xedb88320u:0);
    }
#endif
    return ~value;
}
bool validTiming(const Quality& q,uint32_t tap,uint16_t sweep) {
    return (!tap || (tap>=129 && tap<=q.tapFrames())) && (!sweep || (sweep>=10 && sweep<=10000));
}
unsigned spectralBytes(const Quality& q) {return 2032*(q.banks+1)*4*q.channels;}
bool spectrum(const Quality& q,unsigned mask,const uint8_t* data) {
    if(mask>=(1u<<q.banks)) return false;
    for(unsigned c=0;c<q.channels;++c) {
        for(unsigned j=0;j<2032*q.banks;++j) {
            float value;
            std::memcpy(&value,data,4);
            if(!validMagnitude(value)) return false;
            data+=4;
        }
        data+=2032*4;
    }
    return true;
}
struct Writer {
    std::vector<uint8_t> data;
    template<class T> void add(T value) {
        auto bytes=reinterpret_cast<const uint8_t*>(&value);
        data.insert(data.end(),bytes,bytes+sizeof value);
    }
    bool sound(const Sound& s,const Exchange& exchange) {
        add(s.mode); add(s.quality); add(uint8_t(s.frozen()));
        for(double v:s.values) add(v);
        // Version 2: Sync and the three scatter controls.
        add(uint8_t(s.sync));
        for(double v:s.scatter) add(v);
        // Version 3: Tape and Feedback boost.
        add(s.tape); add(s.boost);
        // Version 4: grain Envelope.
        add(s.envelope);
        if(!s.held) {add(uint32_t(0)); return true;}
        auto c=*s.held;
        auto bank=exchange.read(c);
        if(s.mode>3 || s.quality>3 || bank.size()!=bankBytes) return false;
        auto q=qualities[s.quality];
        if(!validTiming(q,c.tap,c.sweep)) return false;
        auto dataStart=reinterpret_cast<const uint8_t*>(bank.data());
        if(s.mode==3) {
            // Materialize the immutable hop on the non-audio save thread.
            // Only canonical v1 bytes leave this function.
            std::vector<std::byte> resolved;
            if(c.pendingSpectrum) {
                resolved.assign(bank.begin(),bank.end());
                Runtime::resolveSpectrum(resolved.data(),s.quality,c.validMask);
                dataStart=reinterpret_cast<const uint8_t*>(resolved.data());
            }
            if(c.tap || c.sweep || !spectrum(q,c.validMask,dataStart)) return false;
            add(uint32_t(8+spectralBytes(q)));
            add(uint8_t(2)); add(c.tap); add(c.sweep); add(c.validMask);
            data.insert(data.end(),dataStart,dataStart+spectralBytes(q));
            return true;
        }
        if(c.frames>q.capacity || c.head>=q.capacity) return false;
        unsigned width=q.reduced()?1:2;
        add(uint32_t(11+c.frames*q.channels*width));
        add(uint8_t(1)); add(c.tap); add(c.sweep); add(c.frames);
        unsigned oldest=(q.capacity+c.head-c.frames)%q.capacity;
        for(unsigned channel=0;channel<q.channels;++channel) {
            auto src=dataStart+channel*q.channelBytes();
            unsigned first=std::min(c.frames,q.capacity-oldest);
            data.insert(data.end(),src+width*oldest,src+width*(oldest+first));
            data.insert(data.end(),src,src+width*(c.frames-first));
        }
        return true;
    }
};
struct Reader {
    std::span<const uint8_t> bytes;
    uint16_t version{};
    template<class T> bool get(T& value) {
        if(bytes.size()<sizeof value) return false;
        std::memcpy(&value,bytes.data(),sizeof value);
        bytes=bytes.subspan(sizeof value);
        return true;
    }
    bool sound(Sound& s,Exchange& exchange) {
        uint8_t held;
        if(!get(s.mode)||!get(s.quality)||!get(held)||s.mode>3||s.quality>3||held>1) return false;
        for(auto& v:s.values) if(!get(v)||!(v>=0 && v<=1)) return false;
        if(version>=2) {
            uint8_t sync;
            if(!get(sync) || sync>1) return false;
            s.sync=sync;
            for(auto& v:s.scatter) if(!get(v)||!(v>=0 && v<=1)) return false;
        }
        if(version>=3)
            for(double* v:{&s.tape,&s.boost}) if(!get(*v)||!(*v>=0 && *v<=1)) return false;
        if(version>=4 && (!get(s.envelope) || !(s.envelope>=0 && s.envelope<=1))) return false;
        uint32_t size;
        if(!get(size) || size>bytes.size()) return false;
        if(!held) return size==0;
        uint8_t kind;
        uint32_t count,tap;
        uint16_t sweep;
        auto q=qualities[s.quality];
        if(!get(kind) || !get(tap) || !get(sweep) || !validTiming(q,tap,sweep)) return false;
        unsigned width=q.reduced()?1:2;
        uint8_t mask=0;
        if(s.mode==3) {
            if(kind!=2 || tap || sweep || size!=8+spectralBytes(q) ||
               !get(mask) || !spectrum(q,mask,bytes.data())) return false;
        } else if(kind!=1 || !get(count) || count>q.capacity || size!=11+count*width*q.channels) return false;
        auto bank=exchange.acquire();
        if(!bank) return false;
        auto samples=exchange.writable(*bank);
        if(s.mode==3) {
            std::memcpy(samples.data(),bytes.data(),spectralBytes(q));
            bytes=bytes.subspan(spectralBytes(q));
            bank->validMask=mask;
        } else {
            std::fill(samples.begin(),samples.end(),q.reduced()?std::byte{127}:std::byte{});
            for(unsigned channel=0;channel<q.channels;++channel) {
                std::memcpy(samples.data()+channel*q.channelBytes(),bytes.data(),count*width);
                bytes=bytes.subspan(count*width);
            }
            bank->tap=tap;
            bank->sweep=sweep;
            bank->frames=count;
            bank->head=count%q.capacity;
        }
        exchange.seal(*bank);
        s.held=bank;
        return true;
    }
};
}
void releaseSession(const Session& s,Exchange& exchange) {
    exchange.forget(s.active);
    if(s.point) exchange.forget(*s.point);
}
std::vector<uint8_t> encodeState(const Session& s,const Exchange& exchange) {
    Writer w;
    w.data={'C','M','L','S',4,0,0,0,0,0,0,0,0,0,0,0};
    w.add(uint8_t(s.bypass)); w.add(uint8_t(s.point.has_value()));
    if(!w.sound(s.active,exchange) || (s.point && !w.sound(*s.point,exchange))) return {};
    auto length=uint32_t(w.data.size()-16);
    auto hash=crc(std::span(w.data).subspan(16));
    std::memcpy(w.data.data()+8,&length,4);
    std::memcpy(w.data.data()+12,&hash,4);
    return std::move(w.data);
}
std::optional<Session> decodeState(std::span<const uint8_t> bytes,Exchange& exchange) {
    // Version 1 (released), 2 (Sync and scatter), 3 (Tape and Feedback
    // boost) and 4 (Envelope). Older streams load with the controls they
    // lack at their defaults.
    if(bytes.size()>maxStateBytes || bytes.size()<16 || std::memcmp(bytes.data(),"CMLS",4) ||
       bytes[4]<1 || bytes[4]>4 || bytes[5] || bytes[6] || bytes[7]) return {};
    Reader r{bytes.subspan(8),bytes[4]};
    uint32_t length,hash;
    uint8_t bypass,point;
    if(!r.get(length)||!r.get(hash)||length!=r.bytes.size()||hash!=crc(r.bytes)||
       !r.get(bypass)||bypass>1||!r.get(point)||point>1) return {};
    Session s;
    s.bypass=bypass;
    if(point) s.point.emplace();
    if(!r.sound(s.active,exchange) || (point && !r.sound(*s.point,exchange)) || !r.bytes.empty()) {
        releaseSession(s,exchange);
        return {};
    }
    return s;
}
}
