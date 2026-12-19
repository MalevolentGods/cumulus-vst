#include "clouds/dsp/granular_processor.h"
#include "stmlib/utils/random.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using namespace clouds;
namespace {
alignas(16) unsigned char largeArena[118784], smallArena[65408];
GranularProcessor processor;

int release(int frames) {
    int16_t ring[1024]{}, tail[256];
    std::fill_n(tail, 256, 31000); // poison unused samples on short holds
    AudioBuffer<RESOLUTION_16_BIT> buffer;
    buffer.Init(ring, 1024, tail);
    float silence[256]{};
    buffer.WriteFade(silence, frames, 1, false);
    buffer.WriteFade(silence, frames, 1, true);
    return std::any_of(ring, ring+1024, [](auto x) { return x != 0; });
}
}

int main(int argc, char** argv) {
    if (argc != 3 && argc != 4) return 2;
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);  // "emit" writes raw floats
#endif
    std::string_view test(argv[1]);
    if (test == "release") return release(256);
    if (test == "short") return release(32);
    if (test == "shift") {
        uint32_t src[4]{}, dst[9]{};
        Correlator c;
        c.Init(src, dst);
        c.StartSearch(128, 0, 65536);
        c.EvaluateNextCandidate();
        return c.candidate() != 1;
    }
    stmlib::Random::Seed(std::strtoul(argv[2], nullptr, 10));
    processor.Init(largeArena, sizeof largeArena, smallArena, sizeof smallArena);
    processor.set_playback_mode(test == "phase" ? PLAYBACK_MODE_SPECTRAL :
                                test == "stretch" ? PLAYBACK_MODE_STRETCH :
                                PLAYBACK_MODE_GRANULAR);
    processor.set_quality(0);
    processor.Prepare();
    auto& p = *processor.mutable_parameters();
    p.position = p.size = p.texture = p.stereo_spread = test == "tables" ? 1.f : .4f;
    p.density = test == "overlap" ? .5f : .9f;
    p.dry_wet = test == "tables" ? 1.f : .45f;
    ShortFrame in[32], out[32];
    bool audible = false;
    for (int q=0; q<1800; ++q) {
        p.pitch = (test=="pitch" || test=="phase") ? (q<900 ? 48.f : -48.f) : 0;
        p.trigger = q%250==0;
        for (int i=0; i<32; ++i) {
            auto v = short((q*32+i)%73*100-3600);
            in[i] = {v, short(-v)};
        }
        processor.Process(in, out, 32);
        processor.Prepare();
        for (auto sample : out) audible |= sample.l != 0 || sample.r != 0;
        if (argc == 4 && std::fwrite(out, sizeof out, 1, stdout) != 1) return 2;
    }
    return !audible;
}
