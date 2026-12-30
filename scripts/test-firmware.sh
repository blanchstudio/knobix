#!/usr/bin/env bash
# Run the firmware logic tests (tools/sim) on the build machine. Usage: scripts/test-firmware.sh <qmk_firmware dir>
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
Q="$(cd "${1:?qmk_firmware dir}" && pwd)"
cd "$ROOT/tools/sim"
F="-w -I. -Istub -I../../keyboards/kiiboom/cybrix16/keymaps/mpc_fx -I$Q/quantum/midi -I$Q/quantum/midi/bytequeue -I$Q/quantum"
L="irq.c $Q/quantum/midi/midi.c $Q/quantum/midi/midi_device.c $Q/quantum/midi/bytequeue/bytequeue.c"
gcc $F '-DQMK_KEYBOARD_H="stub.h"' test.c $L -o test
gcc $F '-DQMK_KEYBOARD_H="stub.h"' dev.c  $L -o dev
./test
python3 test_page.py ./dev
