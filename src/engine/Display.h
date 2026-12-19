#pragma once
#include "Session.h"
#include <atomic>

namespace cumulus {
struct Display {
    uint64_t clearSequence{},triggers{},generation{},captured{},marked{},applied{};
    std::array<double,9> values=Sound{}.values;
    std::array<double,3> scatter=Sound{}.scatter;
    std::array<float,512> bins{};
    std::array<float,64> voices{};
    double tape{},boost{},envelope{.5};
    float input{},output{},start{},width{},duration{};
    unsigned cleared{},mask{},tap{},sweep{},count{},head{},valid{},capacity=32696;
    uint8_t mode{},quality{};
    bool gate{},frozen{},bypass{},point{},invalid{},recovery{},sync{};
};
struct Region {float start,width,duration,travel;};
Region region(double position,double size,double pitch,unsigned quality=0);

class Displays {
    struct Slot {
        std::atomic<unsigned> pins{};
        // A new slot already contains the all-zero initial spectrum.
        std::optional<uint64_t> spectrum{0};
        Display data;
    };
    Slot slots[3];
    std::atomic<unsigned> current{};
public:
    // One producer, fixed number of reservation attempts. Never overwrite the
    // current slot or a frame still pinned by a controller reader.
    template<class Fill> void publish(std::optional<uint64_t> spectrum,Fill fill) {
        auto active=current.load();
        for(unsigned i=1;i<=2;++i) {
            auto next=(active+i)%3;
            unsigned zero=0;
            if(!slots[next].pins.compare_exchange_strong(zero,~0u)) continue;
            // Reuse only this reserved slot's immutable plane. Time modes
            // always replace the waveform and invalidate the spectral tag.
            auto& slot=slots[next];
            bool reuse=spectrum && slot.spectrum==spectrum;
            if(!reuse) slot.data=Display{};
            slot.spectrum=spectrum;
            fill(slot.data,reuse);
            slots[next].pins=0;
            current=next;
            return;
        }
    }
    Display read();
};
}
