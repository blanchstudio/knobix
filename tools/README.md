# Test tools

## tools/sim (C, runs on a computer)
Compiles the real `keymap.c` against stubs and QMK's own MIDI code (`quantum/midi`).
From this folder, with `Q` = path to qmk_firmware:

    F="-w -I. -Istub -I../../keyboards/kiiboom/cybrix16/keymaps/mpc_fx -I$Q/quantum/midi -I$Q/quantum/midi/bytequeue -I$Q/quantum"
    L="irq.c $Q/quantum/midi/midi.c $Q/quantum/midi/midi_device.c $Q/quantum/midi/bytequeue/bytequeue.c"
    gcc $F '-DQMK_KEYBOARD_H="stub.h"' test.c $L -o test && ./test   # protocol, keys, knobs, group, save, migration
    gcc $F '-DQMK_KEYBOARD_H="stub.h"' dev.c  $L -o dev              # simulated device for the browser tests

`dev` reads lines on stdin: `S <hex bytes>` (MIDI in), `K n` (key 0-15), `P n` (knob push), `E n cw`, `L` (LEDs), `R` (power cycle).

## tools/browser-tests (Node + Playwright)
- `simulated-keyboard.js`: drives the configurator with its built-in simulated keyboard.
- `firmware-bridge.js`: connects the configurator to `../sim/dev`, i.e. the real firmware logic.
Run with `node <script>`; set `CHROME` to the Chrome binary if it is not `/usr/bin/google-chrome`.
