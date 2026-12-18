import subprocess
import sys


def render(seed):
    return subprocess.check_output([sys.argv[1], "normal", str(seed), "emit"], timeout=15)


outputs = set()
for seed in [1, 42, 3735928559]:
    data = render(seed)
    if len(data) != 1800*32*4 or render(seed) != data or data in outputs:
        raise SystemExit(f"Invalid or irreproducible render for seed {seed}")
    outputs.add(data)
