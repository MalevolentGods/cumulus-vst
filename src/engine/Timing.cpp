#include "Timing.h"
#include "Quality.h"
#include <algorithm>
namespace cumulus {
void Timing::restore(unsigned interval,unsigned ticks) {
    *this={interval,ticks,0,0};
}
// Called exactly once per enabled 1 ms quantum. Bypassed frames never enter
// the converter, so they cannot advance either clock.
void Timing::advance(unsigned mode,unsigned quality,unsigned presses) {
    if(mode==3) {*this={}; return;}
    auto q=qualities[quality];
    if(mode==2 || tap) {
        tapElapsed+=q.framesPerMs;
        if(tapElapsed>q.tapFrames()) {tap=0;tapElapsed=0;}
    }
    if(mode==1) sweepElapsed=std::min(10000u,sweepElapsed+1);
    if(!presses) return;
    if(mode==2) {
        tap=presses==1 && tapElapsed>128?tapElapsed:0;
        tapElapsed=0;
    }
    if(mode==1) {
        sweep=presses>1?10:std::max(10u,sweepElapsed);
        sweepElapsed=0;
    }
}
}
