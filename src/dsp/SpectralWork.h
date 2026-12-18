#pragma once
#include "clouds/dsp/parameters.h"
#include "stmlib/fft/shy_fft.h"
#include "stmlib/utils/random.h"
#include <array>
#include <coroutine>
#include <exception>
#include <cstddef>
#include <cstdint>

namespace cumulus {
// There are 1024 internal samples between a frame becoming readable and
// the first affected overlap sample being played. One worker owns both
// channels so they consume the original shared random stream in order.
struct SpectralWork {
    static constexpr int ring=5120, size=4096, num_passes=12, bins=2032;
    struct Channel {
        float magnitudes[6][bins]{};
        uint16_t phase[bins]{},delta[bins]{};
    };
    struct Plane {
        Channel channel[2];
        std::array<float,512> display{};
    } planes[2];
    // Internal to a pinned exchange bank. Never serialized into v1.
    struct Pending {
        clouds::Parameters params{};
        uint32_t seed{};
        unsigned algorithms[2]{};
    } job;
    struct Worker {
        struct promise_type;
        using Handle=std::coroutine_handle<promise_type>;
        struct promise_type {
            static void* operator new(size_t bytes,SpectralWork& owner) {
                if(bytes>sizeof(owner.arena)) std::terminate();
                return owner.arena;
            }
            static void operator delete(void*,size_t) noexcept {}
            Worker get_return_object() {return {Handle::from_promise(*this)};}
            std::suspend_always initial_suspend() noexcept {return {};}
            std::suspend_always final_suspend() noexcept {return {};}
            void return_void() {}
            void unhandled_exception() {std::terminate();}
        };
        Handle handle;
        ~Worker() {handle.destroy();}
    };
    alignas(std::max_align_t) std::byte arena[16384];
    int16_t analysis[2][ring]{}, synthesis[2][ring]{};
    float input[size]{},output[size]{};
    uint32_t synthesis_[bins]{};
    uint8_t bit_rev[256]{};
    stmlib::RotationPhasor<float,num_passes> oscillator;
    stmlib::Random random;
    unsigned algorithms[2]{},quality{},head{},from=2048,mask{},active{};
    // Capture revision advances at job start. Display bins change only
    // when the completed plane becomes visible, or on restore/reset.
    uint64_t revision{},displayVersion{};
    bool busy{},restoreOnly{};
    Worker worker=run();
    void init(unsigned);
    void begin(const clouds::Parameters&,stmlib::Random&);
    void service() {if(busy) worker.handle.resume();}
    Worker run();
    float level(unsigned i,unsigned plane) const;
};
}
