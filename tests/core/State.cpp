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
        auto result=decodeState(bytes,*ex);
        if(file.path().extension()==".bad") {
            CHECK(!result);
            ++bad;
        } else {
            CHECK(result && encodeState(*result,*ex)==bytes);
            ++good;
            releaseSession(*result,*ex);
        }
    }
    CHECK(good==43 && bad>=103);
    std::thread reader([&]{
        for(int i=0;i<2000;++i) {
            auto pin=ex->pin();
            auto bytes=encodeState(*pin.operator->(),*ex);
            CHECK(bytes.size()==97 && decodeState(bytes,*ex));
        }
    });
    for(int i=0;i<2000;++i) {
        Session s;
        s.active.values[0]=i/2000.;
        CHECK(ex->publish(s));
    }
    reader.join();
}
