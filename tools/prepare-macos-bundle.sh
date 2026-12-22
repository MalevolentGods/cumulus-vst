#!/bin/bash
# Run on the private staging copy before signing it.
set -euo pipefail
bundle=$1
tool=$2
version=$3
info="$bundle/Contents/Resources/moduleinfo.json"

# A freshly linked module can yield an empty file even when the SDK exits
# successfully. Retry only that case, then require full SDK validation.
for delay in 0.2 0.5 1; do
    if [[ -s "$info" ]]; then
        break
    fi
    sleep "$delay"
    "$tool" -create -version "$version" -path "$bundle" -output "$info"
done
"$tool" -validate -path "$bundle"
if ! grep -qi '7044BEB7D99844DD80E7D12F065A7357' "$info"; then
    echo "Missing registered Cumulus processor ID in $info" >&2
    exit 1
fi
