"""Render one isolated smoke case per mode and quality, preserving original PCM."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import wave

exe, root, case, seed = sys.argv[1:]
root = Path(root)
fixtures = root.parent/"fixtures"
if not fixtures.exists():
    fixtures.mkdir()
    from generate import generate
    generate(fixtures)

subprocess.run(["ctest", "--test-dir", str(Path(exe).resolve().parent), "-C", "Release",
                "--no-tests=error", "--output-on-failure", "-R", "^(safety_.*|reproducibility)$"],
               check=True, timeout=90)
renders = []
for mode in range(4):
    for quality in range(4):
        source = ("P", "H", "H", "T")[mode]+"-stereo.wav"
        with wave.open(str(fixtures/source)) as stream:
            audio = stream.readframes(stream.getnframes())
        prefix = root/f"{mode}-{quality}"
        prefix.with_suffix(".pcm").write_bytes(audio)
        params = prefix.with_suffix(".params")
        with params.open("w") as controls:
            for q in range(8000):
                print(.2, .4, 0, .2, .5, 1, .35, 0, 0, int(4000<=q<4500),
                      int(q%250==0), int(q%250<5), file=controls)
        subprocess.run([exe, str(prefix), seed, str(mode), str(quality)], check=True, timeout=15)
        data = prefix.with_suffix(".out").read_bytes()
        trace = prefix.with_suffix(".trace").read_text().splitlines()
        variant = prefix.with_suffix(".variant").read_text()
        if variant not in ("original-stretch", "restart-stretch"):
            raise ValueError("Unknown renderer variant")
        if mode == 1 and (not trace or int(trace[-1].split()[-1]) <= 0):
            raise ValueError("No completed searches")
        if len(data)!=len(audio) or not any(data[32000*4:]) or len(trace)!=8000:
            raise ValueError(f"Missing or silent wet output after warm-up in {prefix} ({variant})")
        renders.append(dict(variant=variant, mode=mode, quality=quality, source=source, seed=int(seed),
                            sha256=hashlib.sha256(data).hexdigest(), last=trace[-1]))
(root/"renders.json").write_text(json.dumps(renders, indent=2))
(root/"case.json").write_text(json.dumps(dict(status="pass", settings=dict(reference=variant), trace="renders.json",
    measurements=[dict(value=len(renders),unit="renders")], limits=dict(renders=16))))
