#include "engine/Runtime.h"
#include <fstream>
#include <iostream>
#include <cmath>
#include <string>
#include <stdexcept>
using namespace cumulus;
#define VERIFY(v) do{if(!(v)) throw std::runtime_error(#v);}while(false)

int main(int argc,char** argv) try {
    VERIFY(argc==3 || argc==4);
    unsigned seed=argc==4?std::stoul(argv[3]):42;
    int mode=std::stoi(argv[2]);
    for(int quality=0;quality<4;++quality) {
        auto base=std::string(argv[1])+"/V"+argv[2]+"-"+std::to_string(quality);
        std::ifstream input(base+".pcm",std::ios::binary),params(base+".params");
        std::ifstream expected(base+".out",std::ios::binary),trace(base+".trace");
        std::ofstream actual(base+".actual",std::ios::binary);
        Runtime runtime(seed);
        Pcm in[32],out[32],reference[32];
        Frame wet[32];
        Sound s;
        s.mode=mode; s.quality=quality;
        double power=0,error=0;
        unsigned last=seed;
        for(int q=0;q<8000;++q) {
            VERIFY(input.read((char*)in,sizeof in) && expected.read((char*)reference,sizeof reference));
            for(auto& v:s.values) VERIFY(params>>v);
            s.values[2]=(s.values[2]+48)/96;
            bool frozen,trigger,gate;
            VERIFY(params>>frozen>>trigger>>gate);
            Presses starts{};
            starts[0]=trigger;
            runtime.render(in,out,wet,s,frozen,starts,gate);
            actual.write((char*)out,sizeof out);
            int block,candidate,searches;
            unsigned rng;
            VERIFY(trace>>block>>rng>>candidate>>searches && block==q);
            if(mode==3) {
                VERIFY(runtime.randomState()==rng);
                const int hop=quality<2?32:64;
                if((q+1)%hop && q>0) VERIFY(last==rng);
                last=rng;
            }
            for(int i=0;i<32;++i) {
                VERIFY(std::isfinite(wet[i].l) && std::isfinite(wet[i].r));
                power+=std::pow(reference[i].l,2)+std::pow(reference[i].r,2);
                error+=std::pow(out[i].l-reference[i].l,2)+std::pow(out[i].r-reference[i].r,2);
            }
        }
        std::cout<<base<<" relative error "<<error/power<<std::endl;
        VERIFY(power>0 && error/power<1e-6);
    }
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
