#pragma once
#include <array>
namespace cumulus {
struct Quality {
    unsigned channels,capacity,grains,framesPerMs,banks;
    constexpr unsigned tapFrames() const {return capacity-64;}
    constexpr bool reduced() const {return framesPerMs==16;}
    constexpr unsigned channelBytes() const {return capacity*(reduced()?1:2);}
};
inline constexpr Quality qualities[]={
    {2,32696,32,32,2},{1,59384,40,32,6},{2,65400,46,16,2},{1,118776,57,16,6}
};
// One exchange bank holds every channel of any quality (reduced stereo is largest).
inline constexpr unsigned bankBytes=[]{
    unsigned most=0;
    for(auto q:qualities) most=q.channels*q.channelBytes()>most?q.channels*q.channelBytes():most;
    return most;
}();
static_assert(bankBytes==130800);
}
