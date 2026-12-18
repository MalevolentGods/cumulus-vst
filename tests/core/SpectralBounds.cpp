#include "engine/SpectralBounds.h"
#include <bit>
#include <cmath>
#include <cstdint>
#include <fstream>
using namespace cumulus;
int main(int argc,char** argv) {
    constexpr auto limit=kMaxSpectralMagnitudeV1;
    static_assert(std::bit_cast<uint32_t>(limit)==0x4e000000u);
    if(overlapContribution(1.e22f)!=65536 || overlapContribution(-1.e22f)!=-65536 ||
       overlapContribution(-32767.8f)!=-32767) return 5;
    if(argc!=2 || !validMagnitude(0) || !validMagnitude(limit) ||
       !validMagnitude(std::nextafter(limit,0.f)) || validMagnitude(std::nextafter(limit,INFINITY)) ||
       validMagnitude(-1) || validMagnitude(INFINITY) || validMagnitude(-INFINITY) || validMagnitude(NAN)) return 1;
    std::ifstream in(argv[1],std::ios::binary);
    for(int banks:{2,6}) for(int signal=0;signal<7;++signal) {
        for(int j=0;j<banks*2032;++j) {
            float x;
            if(!in.read(reinterpret_cast<char*>(&x),4) || !validMagnitude(x)) return 2;
        }
        in.ignore(2032*4);
        if(in.gcount()!=2032*4) return 3;
    }
    return in.peek()==EOF?0:4;
}
