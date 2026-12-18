#pragma once
#include <cstdint>
namespace cumulus {
struct Timing {
    unsigned tap{},sweep{},tapElapsed{},sweepElapsed{};
    void advance(unsigned mode,unsigned quality,unsigned presses);
    void restore(unsigned interval,unsigned ticks);
};
}
