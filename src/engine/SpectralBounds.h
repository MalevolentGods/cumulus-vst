#pragma once
#include <algorithm>
#include <cstdint>
namespace cumulus {
// Approved v1 domain. Changes require state compatibility review.
inline constexpr float kMaxSpectralMagnitudeV1=0x1p29f;
constexpr bool validMagnitude(float x) {
    return x>=0 && x<=kMaxSpectralMagnitudeV1;
}
// Even the largest possible opposing signed 16-bit overlap cannot cancel
// a contribution outside this interval enough to change the clipped sample.
inline int32_t overlapContribution(float v) {
    return static_cast<int32_t>(std::clamp(v,-65536.f,65536.f));
}
}
