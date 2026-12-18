#pragma once
#include "stmlib/dsp/atan.h"
#include "stmlib/dsp/units.h"
#include "stmlib/utils/random.h"
#include "stmlib/dsp/dsp.h"
#include <coroutine>
#include <exception>

// Created once before timing. No coroutine creation/destruction at hop boundaries.
struct Worker {
    struct promise_type;
    using Handle=std::coroutine_handle<promise_type>;
    struct promise_type {
        Worker get_return_object() { return {Handle::from_promise(*this)}; }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() { std::terminate(); }
    };
    Handle handle;
    ~Worker() { handle.destroy(); }
};

struct SlicedHop {
    static constexpr int ring=5120, size=4096, num_passes=12;
    static constexpr int size_=2032, fft_size_=size, num_textures_=2;
    struct Channel {
        short analysis[ring]{}, synthesis[ring]{};
        float magnitudes[2][size_]{};
        uint16_t phases[size_]{}, deltas[size_]{};
    } channels[2];
    float input[size]{}, output[size]{};
    uint8_t bit_rev[256]{};
    stmlib::RotationPhasor<float,num_passes> oscillator;
    int head=0, from=2048, slices=0, peak=0;
    int skipped=0, maxDeferred=0;
    bool busy=false;
    const clouds::Parameters& pending;
    clouds::Parameters params{};
    Worker worker;

    explicit SlicedHop(const clouds::Parameters& p):pending(p),worker(run()) {
        oscillator.Init();
        for(int i=0;i<256;++i)
            for(int k=0;k<8;++k) bit_rev[i]|=((i>>k)&1)<<(7-k);
    }
    clouds::FloatFrame step(clouds::FloatFrame sample,bool tiny) {
        using namespace stmlib;
        channels[0].analysis[head]=Clip16(int(sample.l*32768.f));
        channels[1].analysis[head]=Clip16(int(sample.r*32768.f));
        clouds::FloatFrame y{channels[0].synthesis[head]/16384.f,channels[1].synthesis[head]/16384.f};
        head=(head+1)%ring;
        if(head%1024==0) {
            if(busy) std::terminate();
            params=pending;
            busy=true;
            skipped=slices=0;
        }
        // The longest measured job uses 894 of 1024 available frames.
        // Skip at most 96 service slots even for consecutive tiny calls.
        // No catch-up loop and no postponement of input or controls.
        if(busy && tiny && skipped<96) {
            maxDeferred=std::max(maxDeferred,++skipped);
            return y;
        }
        if(busy) {
            ++slices;
            worker.handle.resume();
        }
        return y;
    }
    Worker run() {
        using namespace stmlib;
        using namespace clouds;
        using std::copy; using std::fill;
        using T=float;
        auto phasor=&oscillator;
        auto fast_p2r=[](float magnitude,uint16_t angle,float* re,float* im) {
            *re=magnitude*lut_sin[(angle>>6)+256];
            *im=magnitude*lut_sin[angle>>6];
        };
        for(;;) {
            int budget=112;
#define SLICE() do { if(--budget==0) { co_await std::suspend_always{}; budget=112; } } while(false)
            for(auto& channel:channels) {
                auto& textures_=channel.magnitudes;
                auto phases_=channel.phases;
                auto phases_delta_=channel.deltas;
                float position=params.position, pitch_ratio=SemitonesToRatio(params.pitch);
                for(int j=0;j<size;++j) {
                    SLICE();
                    input[j]=lut_sine_window_4096[j]*channel.analysis[(from+j)%ring];
                }
#include "ScheduleLoops.inc"
                for(int j=0;j<size;++j) {
                    SLICE();
                    auto& dst=channel.synthesis[(from+j)%ring];
                    int value=int(output[j]*lut_sine_window_4096[j]/8192.f);
                    dst=Clip16(value+(j<3072?dst:0));
                }
            }
#undef SLICE
            from=(from+1024)%ring;
            peak=std::max(peak,slices);
            busy=false;
            co_await std::suspend_always{};
        }
    }
};
