#include "engine/Runtime.h"
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace cumulus;
#define CHECK(x) do {if(!(x)) throw std::runtime_error(#x);}while(false)

static void edges(unsigned seed) {
    Runtime r(seed);
    Sound s;
    s.values[3]=.5; s.values[5]=1;
    Pcm in[32]{},out[32]{};
    Frame wet[32]{};
    Presses presses{};
    for(auto& v:in) v={3000,-2000};
    for(int i=0;i<200;++i) {
        r.render(in,out,wet,s,true,presses);
        for(auto v:wet) CHECK(!v.l && !v.r);
    }
    CHECK(!r.valid());
    for(int i=0;i<1100;++i) r.render(in,out,wet,s,false,presses);
    CHECK(r.valid()==32696 && !r.starts());
    auto head=r.head();
    for(int count:{32,39}) {
        auto prev=r.starts(),lost=r.drops();
        presses[0]=1; presses[1]=2; presses[7]=count-3;
        r.render(in,out,wet,s,true,presses);
        CHECK(r.starts()==prev+32 && r.drops()==lost+count-32);
        CHECK(r.head()==head);
        presses={};
        for(int i=0;i<1200;++i) r.render(in,out,wet,s,true,presses);
        CHECK(r.starts()==prev+32);
    }
    presses[31]=1;
    r.render(in,out,wet,s,true,presses);
    CHECK(r.starts()==65);
    s.values[7]=s.values[8]=.96;
    s.values[3]=.05;
    for(int i=0;i<1500;++i) r.render(in,out,wet,s,false,{});
    for(auto& v:in) v={};
    s.values[7]=s.values[8]=0;
    double energy=0;
    for(int i=0;i<60000;++i) {
        r.render(in,out,wet,s,false,{});
        for(auto v:wet) {
            CHECK(std::isfinite(v.l) && std::isfinite(v.r));
            if(i>=59000) energy+=v.l*v.l+v.r*v.r;
        }
    }
    CHECK(energy/64000<1e-9);
    r.reset(seed);
    CHECK(!r.valid() && !r.starts() && !r.drops() && r.randomState()==seed);
    for(int i=0;i<1200;++i) {
        r.render(in,out,wet,Sound{},false,{});
        for(auto v:out) CHECK(!v.l && !v.r);
    }
}

int main(int argc,char** argv) try {
    CHECK(argc>=2);
    auto seed=unsigned(std::stoul(argv[1]));
    edges(seed);
    for(int i=2;i<argc;++i) {
        std::string path=argv[i];
        std::ifstream input(path+".pcm",std::ios::binary),params(path+".params");
        std::ifstream reference(path+".out",std::ios::binary),trace(path+".trace");
        std::ofstream actual(path+".actual",std::ios::binary),events(path+".grains");
        Runtime r(seed);
        Pcm in[32],out[32],expected[32];
        Frame wet[32];
        unsigned q=0;
        double energy=0,error=0;
        while(input.read((char*)in,sizeof in)) {
            Sound s;
            for(auto& x:s.values) CHECK(params>>x);
            s.values[2]=(s.values[2]+48)/96;
            bool frozen,trigger,gate;
            CHECK(params>>frozen>>trigger>>gate);
            Presses presses{};
            presses[0]=trigger;
            auto prev=r.starts();
            r.render(in,out,wet,s,frozen,presses);
            CHECK(reference.read((char*)expected,sizeof expected));
            uint32_t block,rng;
            int candidate,completed;
            CHECK(trace>>block>>rng>>candidate>>completed);
            events<<q<<' '<<r.starts()<<' '<<r.drops()<<' '<<r.randomState()<<'\n';
            CHECK(block==q++ && rng==r.randomState());
            if(s.values[3]>=.47 && s.values[3]<=.53) CHECK(r.starts()==prev+trigger);
            actual.write((char*)out,sizeof out);
            for(int j=0;j<32;++j) {
                energy+=std::pow(expected[j].l,2)+std::pow(expected[j].r,2);
                error+=std::pow(expected[j].l-out[j].l,2)+std::pow(expected[j].r-out[j].r,2);
            }
        }
        std::cout<<path<<" starts="<<r.starts()<<" relative error="<<error/energy<<std::endl;
        CHECK(q==8000 && energy>0 && error/energy<1e-6 && r.starts());
    }
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
