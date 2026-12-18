#include "clouds/dsp/granular_processor.h"
#include "stmlib/utils/random.h"
#include <charconv>
#include <cmath>
#include <fstream>
#include <string>

namespace {
alignas(16) unsigned char large[118784], small[65408];
clouds::GranularProcessor processor;

bool parse(std::string_view text, unsigned& value) {
    auto end = text.data()+text.size();
    auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}
}

int main(int argc, char** argv) {
    unsigned seed, mode, quality;
    if (argc != 5 || !parse(argv[2], seed) || !parse(argv[3], mode) ||
        !parse(argv[4], quality) || mode > 3 || quality > 3) return 2;
    std::string path = argv[1];
    std::ifstream input(path+".pcm", std::ios::binary), controls(path+".params");
    std::ofstream output(path+".out", std::ios::binary), trace(path+".trace");
    if (!input || !controls || !output || !trace) return 3;
#ifdef CUMULUS_RESTART_STRETCH
    constexpr auto variant = "restart-stretch";
#else
    constexpr auto variant = "original-stretch";
#endif
    if (!(std::ofstream(path+".variant") << variant).flush()) return 3;
    stmlib::Random::Seed(seed);
    processor.Init(large, sizeof large, small, sizeof small);
    processor.set_playback_mode(static_cast<clouds::PlaybackMode>(mode));
    processor.set_quality(quality);
    processor.Prepare();
    auto& p = *processor.mutable_parameters();
    clouds::ShortFrame in[32], out[32];
    static_assert(sizeof in == 128);
    unsigned q = 0;
    while (input.peek() != EOF) {
        if (!input.read(reinterpret_cast<char*>(in), sizeof in)) return 4;
        if (!(controls >> p.position >> p.size >> p.pitch >> p.density >> p.texture
              >> p.dry_wet >> p.stereo_spread >> p.feedback >> p.reverb
              >> p.freeze >> p.trigger >> p.gate)) return 5;
        for (float value : {p.position,p.size,p.density,p.texture,p.dry_wet,
                            p.stereo_spread,p.feedback,p.reverb})
            if (!(value >= 0 && value <= 1)) return 6;
        if (!(std::abs(p.pitch) <= 48)) return 6;
        processor.Process(in, out, 32);
        processor.Prepare();
        if (!processor.search().done()) return 7;
        output.write(reinterpret_cast<char*>(out), sizeof out);
        trace << q++ << ' ' << stmlib::Random::state() << ' '
              << processor.search().candidate() << ' ' << processor.search().completed() << '\n';
    }
    controls >> std::ws;
    return q && !input.bad() && controls.eof() && output.flush() && trace.flush() ? 0 : 8;
}
