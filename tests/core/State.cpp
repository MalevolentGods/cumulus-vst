#include "engine/StateCodec.h"
#include "engine/Exchange.h"
#include <filesystem>
#include <fstream>
#include <thread>
#include <stdexcept>
using namespace cumulus;
#define CHECK(x) do {if(!(x)) throw std::runtime_error(#x);}while(false)
int main(int argc,char** argv) {
    CHECK(argc==2);
    auto ex=std::make_unique<Exchange>();
    int good=0,bad=0;
    for(auto& file:std::filesystem::directory_iterator(argv[1])) {
        std::ifstream in(file.path(),std::ios::binary);
        std::vector<uint8_t> bytes(std::istreambuf_iterator<char>(in),{});
        if(file.path().extension()==".upgraded") continue;
        auto result=decodeState(bytes,*ex);
        if(file.path().extension()==".bad") {
            CHECK(!result);
            ++bad;
        } else {
            // Version 1 streams re-encode as version 2 with the Beads
            // controls at their defaults. Version 2 streams round-trip.
            auto upgraded=file.path();
            upgraded.replace_extension(".upgraded");
            auto expected=bytes;
            if(std::filesystem::exists(upgraded)) {
                std::ifstream up(upgraded,std::ios::binary);
                expected.assign(std::istreambuf_iterator<char>(up),{});
                CHECK(bytes[4]==1 && expected[4]==2);
            } else CHECK(bytes[4]==2);
            CHECK(result && encodeState(*result,*ex)==expected);
            ++good;
            releaseSession(*result,*ex);
        }
    }
    CHECK(good==46 && bad>=110);
    std::thread reader([&]{
        for(int i=0;i<2000;++i) {
            auto pin=ex->pin();
            auto bytes=encodeState(*pin.operator->(),*ex);
            CHECK(bytes.size()==122 && decodeState(bytes,*ex));
        }
    });
    for(int i=0;i<2000;++i) {
        Session s;
        s.active.values[0]=i/2000.;
        CHECK(ex->publish(s));
    }
    reader.join();
}
