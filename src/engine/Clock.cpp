#include "Clock.h"
#include <numbers>
#include <numeric>
namespace cumulus {
void Clock::Filter::setup(int input,int output,bool reverse) {
    int gcd=std::gcd(input,output);
    step=output/gcd; limit=input/gcd;
    taps.resize(step);
    double cutoff=.92*std::min(1.,double(output)/input);
    for(unsigned p=0;p<step;++p) {
        double sum=0;
        const double center=reverse?32.-double(p)/step:31.+double(p)/step;
        for(int j=0;j<64;++j) {
            double x=j-center;
            double window=.5+.5*std::cos(std::numbers::pi*x/32.);
            double angle=std::numbers::pi*x*cutoff;
            sum+=taps[p][j]=float(window*(angle==0?1:std::sin(angle)/angle));
        }
        for(auto& v:taps[p]) v/=sum;
    }
}
void Clock::setup(int rate) {
    down.setup(rate,32000,false);
    up.setup(32000,rate,true);
    // Source index starts at the first completed rational interval. The
    // causal upsampler reads before push and assembly adds 31 core frames.
    extra=std::lround(.004*rate)-std::lround(32.+63.*rate/32000.);
    clear();
}
void Clock::clear() {
    up.clear(); down.clear(); in={}; wet={}; index=0;
}
}
