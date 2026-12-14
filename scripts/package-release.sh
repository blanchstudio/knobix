#!/usr/bin/env bash
# Build the release files from a compiled firmware.
# Usage: scripts/package-release.sh <dir with knobix_vX.bin> <output dir>
# Output: knobix_vX.bin, knobix-configurator-vX.html, knobix-factory-vX.json, knobix-vX.zip, SHA256SUMS.txt
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
V="$(cat "$ROOT/VERSION")"; BIN="${1:?firmware dir}/knobix_v$V.bin"; OUT="${2:?output dir}"
[ -f "$BIN" ] || { echo "::error::$BIN not found"; exit 1; }
FACTORY="$ROOT/configurator/saved configuration/Knobix Factory v$(echo "$V" | cut -d. -f1,2).json"
[ -f "$FACTORY" ] || { echo "::error::missing $FACTORY"; exit 1; }

rm -rf "$OUT"; mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"; T="$(mktemp -d)"; P="$T/knobix-v$V"
mkdir -p "$P/firmware" "$P/configurator" "$P/docs"
cp "$BIN" "$P/firmware/"
cp -r "$ROOT/keyboards" "$ROOT/tools" "$ROOT/scripts" "$P/"
cp "$ROOT/README.md" "$ROOT/CHANGELOG.md" "$ROOT/LICENSE" "$ROOT/VERSION" "$P/"
cp "$ROOT/configurator/knobix-configurator.html" "$P/configurator/knobix-configurator-v$V.html"
cp "$ROOT/configurator/README.md" "$P/configurator/"
cp -r "$ROOT/configurator/saved configuration" "$P/configurator/"
cp -r "$ROOT/docs/user-guide" "$P/docs/user-guide-v$V"
cp -r "$ROOT/docs/configurator-mockup" "$P/docs/"
sed -i "s#knobix-configurator\.html'#knobix-configurator-v$V.html'#" "$P"/tools/browser-tests/*.js
rm -f "$P/tools/sim/test" "$P/tools/sim/dev"
( cd "$T" && TZ=UTC find "knobix-v$V" -exec touch -d "@${SOURCE_DATE_EPOCH:-0}" {} + && find "knobix-v$V" -print | LC_ALL=C sort | zip -qX -@ "$OUT/knobix-v$V.zip" )

cp "$BIN" "$OUT/"
cp "$ROOT/configurator/knobix-configurator.html" "$OUT/knobix-configurator-v$V.html"
cp "$FACTORY" "$OUT/knobix-factory-v$V.json"
( cd "$OUT" && sha256sum * > SHA256SUMS.txt && cat SHA256SUMS.txt )
rm -rf "$T"
