#!/bin/bash
# Exercise recovery without modifying the signed candidate.
set -euo pipefail
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
bundle="$temp/Cumulus.vst3"
cp -R "$1" "$bundle"
info="$bundle/Contents/Resources/moduleinfo.json"
: > "$info"
bash "$2" "$bundle" "$3" "$4"
test -s "$info"

# Nonempty metadata for a different class must fail rather than be replaced.
sed -i '' 's/7044BEB7/00000000/g' "$info"
if bash "$2" "$bundle" "$3" "$4"; then
    echo "Accepted an incorrect processor class" >&2
    exit 1
fi
