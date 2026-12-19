#pragma once
#include "Session.h"
#include "Timing.h"
#include <memory>
#include <span>

namespace cumulus {
struct Frame {float l,r;};
struct Pcm {int16_t l,r;};
using Presses=std::array<uint8_t,32>;
class Runtime {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    explicit Runtime(uint32_t seed=1);
    ~Runtime();
    void reset(uint32_t seed=1,unsigned quality=0) noexcept;
    // grid: Sync steps per core frame (Granular only), or null.
    void render(const Pcm*,Pcm*,Frame*,const RenderControls&,bool,const Presses&,bool gate=false,
                bool externalClock=false,const Presses* grid=nullptr) noexcept;
    // Host tempo for synced Looping Delay. Kept across resets.
    void tempo(double bpm) noexcept;
    uint32_t randomState() const;
    uint64_t starts() const;
    uint64_t drops() const;
    unsigned head() const;
    unsigned mask() const;
    uint64_t spectrumDisplayVersion() const;
    uint64_t spectrumRevision() const;
    bool spectrumPending() const;
    void serviceSpectrum() noexcept;
    bool saveSpectrum(std::byte*) const;
    static void resolveSpectrum(std::byte*,unsigned quality,unsigned mask);
    void restoreSpectrum(const std::byte*,unsigned mask,bool pending=false);
    Timing timing() const;
    void changeMode(unsigned);
    void restoreTiming(unsigned tap,unsigned sweep);
    void describe(struct Display&,bool reuseBins=false);
    unsigned valid() const;
    void saveCapture(std::byte*) const;
    bool restoreCapture(std::span<const std::byte>,unsigned head,unsigned frames);
    bool guardsValid() const;
};
void prepareMix() noexcept;
float mix(float original,float wet,float blend) noexcept;
}
