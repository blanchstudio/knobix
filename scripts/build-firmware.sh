#!/usr/bin/env bash
# Build the Knobix firmware with QMK pinned at QMK_COMMIT.
# Usage: scripts/build-firmware.sh <qmk_firmware dir> <output dir>
# Needs: git, python3 with the `qmk` package, gcc-arm-none-eabi, libnewlib-arm-none-eabi, dfu-util.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QMK="${1:?qmk_firmware dir}"; OUT="${2:?output dir}"
QMK_COMMIT="$(cat "$ROOT/scripts/QMK_COMMIT")"
VERSION="$(cat "$ROOT/VERSION")"

# The major.minor of VERSION must match the one the firmware reports (FW_MAJOR.FW_MINOR in keymap.c);
# a patch release (1.4.1) ships the same firmware with fixed docs or site.
KM="$ROOT/keyboards/kiiboom/cybrix16/keymaps/mpc_fx/keymap.c"
FW="$(sed -n 's/^#define FW_MAJOR \([0-9]*\).*/\1/p' "$KM").$(sed -n 's/^#define FW_MINOR \([0-9]*\).*/\1/p' "$KM")"
if [ "$FW" != "$(echo "$VERSION" | cut -d. -f1,2)" ]; then
  echo "::error::VERSION says $VERSION but keymap.c says $FW (FW_MAJOR.FW_MINOR)"; exit 1
fi

if [ ! -d "$QMK/.git" ]; then
  git clone --filter=blob:none --no-checkout https://github.com/qmk/qmk_firmware "$QMK"
fi
git -C "$QMK" fetch --filter=blob:none origin "$QMK_COMMIT" 2>/dev/null || true
git -C "$QMK" checkout -q --force "$QMK_COMMIT"
git -C "$QMK" clean -qfdx -e lib
git -C "$QMK" submodule update --init --recursive --depth 1 -q

rm -rf "$QMK/keyboards/kiiboom"
cp -r "$ROOT/keyboards/kiiboom" "$QMK/keyboards/"
make -C "$QMK" kiiboom/cybrix16:mpc_fx

mkdir -p "$OUT"
cp "$QMK/kiiboom_cybrix16_mpc_fx.bin" "$OUT/knobix_v$VERSION.bin"
( cd "$OUT" && sha256sum "knobix_v$VERSION.bin" && stat -c '%s bytes' "knobix_v$VERSION.bin" )
