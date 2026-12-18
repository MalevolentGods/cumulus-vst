"""Apply checked substitutions to a private build copy of the locked sources."""
from pathlib import Path
import sys

source, output = map(Path, sys.argv[1:])
dsp = output / "clouds/dsp"
edits = {}


def change(path, before, after, count=1):
    path = dsp / path
    data = edits.get(path, (source/path.relative_to(output)).read_text())
    if data.count(before) != count:
        raise ValueError(f"Unexpected upstream text in {path}: {before}")
    edits[path] = data.replace(before, after)


change("audio_buffer.h", "int32_t crossfade_counter_;",
       "int32_t crossfade_counter_;\n  int32_t release_index_;")
change("audio_buffer.h", "if (!write) {", """if (!write) {
      if (release_index_) crossfade_counter_ = 0; // New hold
      release_index_ = 0;""")
change("audio_buffer.h", "crossfade_counter_ = 0;\n  ", "crossfade_counter_ = release_index_ = 0;\n  ", 2)
change("audio_buffer.h", "tail_[kCrossFadeSize - crossfade_counter_]", "tail_[release_index_++]")
change("correlator.cc", "destination_bits |= destination[i + 1]", "if (offset_bits) destination_bits |= destination[i + 1]")
change("granular_sample_player.h", "grain_size_hint_ / target_num_grains;",
       "target_num_grains > 0 ? grain_size_hint_ / target_num_grains : 0.0f;")
change("granular_sample_player.h", "bool seed_deterministic = ", "bool seed_deterministic = target_num_grains > 0 && ")
change(output/"stmlib/dsp/dsp.h", "float a = table[index_integral];", """float a = table[index_integral];
  if (index_fractional == 0.0f) return a;""", 2)
change(output/"stmlib/fft/shy_fft.h", "[-j]", "[-static_cast<int>(j)]", 6)
change("pvoc/frame_transformation.cc", "static_cast<float>(phases_delta_[i]) * pitch_ratio);",
       "static_cast<int32_t>(static_cast<float>(phases_delta_[i]) * pitch_ratio));")
change("granular_processor.h", "PitchShifter pitch_shifter_;", """PitchShifter pitch_shifter_;
  uint16_t pitch_memory_[4096];""")
# A legal ramp to 1 can accumulate above the last knot by a few ulps.
change("granular_processor.cc", "float dry_wet = dry_wet_mod.Next();",
       "float dry_wet = std::clamp(dry_wet_mod.Next(), 0.0f, 1.0f);")
change("granular_processor.cc", "correlator_.EvaluateSomeCandidates();",
       "for (int i=0; i<4 && !correlator_.done(); ++i) correlator_.EvaluateSomeCandidates();")
change("granular_processor.cc", "(uint16_t*)correlator_data", "pitch_memory_")
change("granular_processor.h", "void Prepare();", """void Prepare();
  Correlator& search() { return correlator_; }""")
change("correlator.h", "return offset_ +", """if (!done_) std::abort();
    return offset_ +""")
change("correlator.h", "inline bool done()", "int completed() const { return completed_; }\n  inline bool done()")
change("correlator.h", "bool done_;", "bool done_;\n  int completed_ = 0;")
change("correlator.cc", "done_ = candidate_ >= size_;", "done_ = candidate_ >= size_;\n  if (done_) ++completed_;")
change("correlator.h", "namespace clouds {", "#include <cstdlib>\nnamespace clouds {")
# Defined upstream silence stays reproducible without the restart build flag.
change("window.h", "first_sample_ = (start", """
#ifdef CUMULUS_RESTART_STRETCH
    done_ = half_ = false;
#endif
    first_sample_ = (start""")
for file in source.rglob("*"):
    if file.is_file():
        dest = output / file.relative_to(source)
        data = edits[dest].encode() if dest in edits else file.read_bytes()
        if not dest.exists() or dest.read_bytes() != data:
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
