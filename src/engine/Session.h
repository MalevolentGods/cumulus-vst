#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace cumulus {
enum class Recovery : uint8_t { None, InvalidState, UnsupportedVersion, Busy };
struct Capture {
    uint8_t bank;
    uint64_t generation;
    uint32_t frames{}, head{}, tap{};
    uint16_t sweep{};
    uint8_t validMask{};
    bool pendingSpectrum{};
};
struct RenderControls {
    uint8_t mode{}, quality{};
    std::array<double,9> values{.2,.4,.5,.2,.5,.45,.35,0,0};
    // Beads additions (state v2): tempo sync and Position, Size and Pitch
    // scatter, normalized like parameters 113–116. Centered scatter is off.
    bool sync{};
    std::array<double,3> scatter{.5,.5,.5};
    // State v3: Tape character and Feedback boost (parameters 117 and 118).
    // Zero is off.
    double tape{}, boost{};
    // State v4: grain Envelope (parameter 119). Centered keeps the Texture
    // shape; left percussive, right reverse.
    double envelope{.5};
};
struct Sound : RenderControls {
    std::optional<Capture> held;
    bool frozen() const noexcept { return held.has_value(); }
};
// Only the processor mutates its working copy. Bank references in published
// sessions remain immutable while a reader or the return point retains them.
struct Session {
    Sound active;
    std::optional<Sound> point;
    bool bypass{};
    uint64_t generation{};
    Recovery recovery{};
};
}
