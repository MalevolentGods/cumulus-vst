"""Emit resumable FFT and spectral loops from the selected source tree.

The T019 probe retains its original restricted stimulus. Production uses
the portable modifier, including random refresh, synthesis phase and gate.
"""
from pathlib import Path
import re
import sys

source, output = map(Path, sys.argv[1:3])
production = sys.argv[3:] == ["--production"]
fft = (source/"stmlib/fft/shy_fft.h").read_text()
modifier = (source/"clouds/dsp/pvoc/frame_transformation.cc").read_text()
parts = [text[:text.index("// ----")] for text in (fft, modifier)]


def loop(body, pattern):
    body, count = re.subn(pattern, r"\g<0> SLICE();", body)
    if not count:
        raise ValueError("Missing work loop")
    return body


def transform(name):
    section = fft.split("struct "+name+"Transform {")[1]
    body = section.split("Phasor* phasor) {")[1].split("\n  }\n")[0]
    body = loop(body, r"for \(size_t [ij] = [01]; [ij] < (?:size|n_2); .*?\) \{")
    parts.append("{\n"+body+"\n}")


def bins(name, bindings):
    body = modifier.split("void FrameTransformation::"+name+"(")[1]
    body = body.split(") {", 1)[1].split("\n}")[0]
    body = loop(body, r"for \(int32_t i = .*?; i < size_; \+\+i\) \{")
    if name == "QuantizeMagnitudes":
        # A whole-plane reduction dominates the short callback even with
        # the FFT butterflies split. Preserve first-maximum semantics.
        before = "float norm = *std::max_element(&xf_polar[0], &xf_polar[size_]);"
        if body.count(before) != 1:
            raise ValueError("Expected the spectral normalization pass")
        body = body.replace(before, """float norm = xf_polar[0];
    for (int i=1; i<size_; ++i) {
      SLICE();
      if (norm < xf_polar[i]) norm = xf_polar[i];
    }""")
    if production and name=="AddGlitch":
        for action in ("= 0.0f", "*= 8.0f"):
            old = "*std::max_element(&x[0], &x[size_]) " + action + ";"
            if body.count(old)!=1:
                raise ValueError("Missing glitch peak search")
            body = body.replace(old, """{
              int peak=0;
              for(int i=1;i<size_;++i) {
                SLICE();
                if(x[peak]<x[i]) peak=i;
              }
              x[peak] """ + action + "; }")
    parts.append("{\n"+bindings+"\n"+body+"\n}")


transform("Direct")
parts.append("output[0] = output[2048] = 0;")
parts.append("if (!params.freeze) {")
bins("RectangularToPolar", "auto fft_data=output;")
bins("StoreMagnitudes", "auto xf_polar=output; float feedback=params.spectral.refresh_rate;")
parts.append("}")
bins("ReplayMagnitudes", "auto xf_polar=input;")
warp = modifier.split("\nconst float kWarpPolynomials")[1].split("};")[0]
parts.append("const float kWarpPolynomials" + warp + "};")
bins("WarpMagnitudes", "auto source=input, xf_polar=output; float amount=params.spectral.warp;")
bins("ShiftMagnitudes", "auto source=output, xf_polar=input;")
if production:
    parts.append("if(params.gate) {")
    bins("AddGlitch","auto xf_polar=input;")
    parts.append("}")
bins("QuantizeMagnitudes", "auto xf_polar=input; float amount=params.spectral.quantization;")
bins("SetPhases", "auto destination=input; float phase_randomization=params.spectral.phase_randomization;")
bins("PolarToRectangular", "auto fft_data=input;")
if production:
    parts.append("if(!params.gate) rng_->GetSample(); input[0]=input[2048]=0;")
else:
    parts.append("Random::GetSample(); input[0]=input[2048]=0;")
transform("Inverse")
output.write_text("\n".join(parts))
