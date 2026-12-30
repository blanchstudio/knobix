# Knobix

Open-source firmware and a web configurator that turn a **KiiBOOM Cybrix 16** (16 RGB keys, 3 push knobs,
STM32F103) into a class-compliant **USB MIDI controller** for an External Device (built for an MPC Live 2,
works with any USB MIDI host). Settings live in the keyboard and are edited from the browser over USB MIDI
(SysEx), with no reflashing.

- **Website**: https://knobix.io/
- **Configurator** (Chrome / Edge): https://knobix.io/#configurator
- **User guide**: https://knobix.io/#guide
- **Downloads**: [GitHub Releases](https://github.com/blanchstudio/knobix/releases/latest)

> **No warranty.** Knobix is provided "as is", without warranty of any kind (see sections 11 and 12 of the
> [GPL](LICENSE)). Flashing replaces the keyboard's original firmware, which cannot be backed up first, and
> is done at your own risk.
>
> **Not affiliated with KiiBOOM.** Knobix is an independent project, not affiliated with, endorsed by or
> sponsored by KiiBOOM. "KiiBOOM" and "Cybrix 16" only name the compatible hardware and belong to their owner.

## Repository

| Path | What it is |
| --- | --- |
| `keyboards/kiiboom/cybrix16/` | QMK board definition (pins, matrix, LEDs, encoders). Origin: KiiBOOM-Official/qmk_firmware branch `cybrix16`, ported by UkeHa/cybrix16-via |
| `keyboards/kiiboom/cybrix16/keymaps/mpc_fx/keymap.c` | All Knobix logic: key actions, FX, pages, knobs, group, LEDs, settings, SysEx protocol |
| `keyboards/kiiboom/cybrix16/keymaps/mpc_fx/config.h` | Build-time options: settings block size, pulse modes, double-tap window, knob direction, LED level, FX colours |
| `keyboards/kiiboom/cybrix16/keymaps/led_test/` | Diagnostic keymap used to find the 17th LED pins (not part of the release) |
| `configurator/knobix-configurator.html` | The web configurator, one self-contained file, with a simulated keyboard to try it without hardware |
| `configurator/saved configuration/` | Saved setups. Holds the factory setup |
| `docs/user-guide/` | User guide (one HTML page) |
| `docs/configurator-mockup/` | First UI mockup (superseded by the configurator) |
| `website/` | Home page of the website; the configurator and guide are added at build time |
| `tools/sim/` | Host build of the real `keymap.c` with QMK's MIDI code: unit test and a simulated device |
| `tools/browser-tests/` | Playwright scripts driving the configurator in Chrome |
| `scripts/` | Build, test, packaging and site scripts used by CI (`QMK_COMMIT` pins the QMK version) |
| `VERSION`, `CHANGELOG.md` | Current version and release notes |

## What it does

- Every key has an action: **Toggle** (127 on, 0 off, colours chosen), **FX**
  (red off, blue on and selected, green on; tap = on and select, double tap = off; or Hold mode: on while held)
  or **Sequencer** (starts and stops a sequence in time with the incoming MIDI clock).
- A page can also be a **Sequencer page**: all 16 keys edit the steps of one sequence, play its scale as pads, or record
  what you play. Up to 16 sequences are kept in the keyboard, edited in the configurator or on the keys.
- Each FX key has an on/off CC and three CCs, **Param 1, 2, 3**, sent by the three knobs while it is blue.
- Rows 2-4 hold **1 to 5 pages** of 12 keys; row 1 is the same on every page. Toggle keys with the same CC on
  different pages switch on and off together.
- Each knob push: previous page, next page, **FX group on/off** (exactly one knob), or nothing.
  The group turns the ticked FX on/off together; while on, turning that knob moves their Param 1.
- Colours: page colour, per-key off and on colours (rows 2-4), shared on colour, top-row toggle colours (10-colour palette).
- **Keyboard name** (16 characters) stored in the keyboard, shown by the configurator to tell units apart.
  The USB/MIDI name stays "Knobix".
- Toggles, FX and knobs use MIDI channel 1; each Sequencer key or page has its own channel. At power-up every FX on/off CC is sent as 0 after 1.5 s.
- Factory setup = **Knobix Factory v1.5** (same layout as v1.2: FX on the top row CC 102-117,
  pages CC 20-27 / 70-77 / 78-83,118,119 / 85-92 / 3,9,14-19, mutes CC 28-31, group on the big knob).

## Configurator

Open it [online](https://knobix.io/#configurator), or offline with
`knobix-configurator-vX.Y.html` from a release, in Chrome or Edge (macOS, Windows, Linux, ChromeOS, Android). Not Safari, not iPhone/iPad. Edits show live on the keyboard LEDs; **Save** writes them
to its memory. Unplugged keyboard: "No keyboard" (red dot), edits kept and sent on replug.
Setups: named setups saved as .json in `saved configuration` (Chrome asks for the folder once).
The **Sequences** tab edits the sequences and keeps a library folder of them. Play can send the MIDI clock to Knobix.

## Flash (Apple Silicon Mac)

QMK Toolbox + Rosetta 2 (`softwareupdate --install-rosetta --agree-to-license`). Open `knobix_vX.Y.bin`,
unplug, hold the top-left key while plugging in, wait for "STM32Duino ... (1EAF:0003)", click Flash.
`LIBUSB_ERROR_IO` after "Download done" is normal. Linux: `dfu-util -d 1EAF:0003 -a 2 -R -D knobix_vX.Y.bin`.

**Updating from v1.4.1 or older resets the keyboard to the factory setup.** Save your setup first with the
[v1.4.1 configurator](https://github.com/blanchstudio/knobix/releases/download/v1.4.1/knobix-configurator-v1.4.1.html) (the v1.5 one cannot read a v1.4 keyboard), flash,
then load the file in the v1.5 configurator. Going back to an older firmware resets the settings too.

## Build

The CI builds every commit (see below). To build by hand on Debian/Ubuntu:

    sudo apt-get install gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi dfu-util
    python3 -m venv ~/qmkenv && ~/qmkenv/bin/pip install qmk && export PATH=~/qmkenv/bin:$PATH
    scripts/build-firmware.sh ../qmk_firmware fw     # clones QMK at scripts/QMK_COMMIT, writes fw/knobix_vX.Y.bin
    scripts/test-firmware.sh ../qmk_firmware         # firmware logic tests on the PC

Builds are reproducible: the same commit gives the same binary, byte for byte
(v1.3: SHA-256 `2cfa3ccc0dab4315a0a56257bd73086d9aa21b664474700bfbc73e17d3f5bd41`).

## Environments and releases

| Environment | Trigger | Site | Firmware |
| --- | --- | --- | --- |
| dev | push to `dev` | https://knobix.io/dev/ | workflow artifact |
| test | push to `main` (merge of `dev`) | https://knobix.io/test/ | pre-release `test-latest` |
| production | push to `prod` (fast-forward from `main`) | https://knobix.io/ | GitHub Release `vX.Y` (tag created by CI) |

Day-to-day work goes to `dev`. When a version is ready to try, `dev` is merged into `main` with a pull request.
To publish, bump `VERSION` (it must match `FW_MAJOR.FW_MINOR` in `keymap.c`), add a `## vX.Y` section to
`CHANGELOG.md`, merge into `main`, then push `main` to `prod`. The production job waits for the owner's approval
in GitHub Actions, then tags `vX.Y`, publishes the Release and updates the site. Pushing a tag `vX.Y` by hand does the same.
If the release for `VERSION` already exists, a push to `prod` only updates the website.

## Settings block and SysEx protocol

Settings: 2000 bytes (`knobix_cfg_t` in `keymap.c`), every byte 0..127, saved with QMK's
`eeconfig_*_user_datablock` (wear-levelled flash). Layout 6:
header 16 bytes (magic 0x4B, layout, channel, page count, 5 page colours, shared "on" colour, top-row toggle
off/on colours, 3 knob push actions, reserved), 64 keys x 6 bytes (flags, CC, Param 1-3 CC, own "off"
colour or 127; a Toggle key uses the Param 1 byte as its own "on" colour, 127 = shared), name 16 bytes, then a pool of
1584 bytes that holds the sequences one after the other.
Key flags: 0x01 FX, 0x02 FX group, 0x04 Sequencer, 0x08 Hold, 0x10 Sequencer page (on the 12 keys of the page; the first
one holds the sequence, its channel and its launch settings).
Key slots: 0-3 top row, then 4 + page*12 + key for rows 2-4 (key 0-11, left to right, top to bottom).
The configurator v1.5 needs firmware 1.5.

SysEx `F0 7D 4B 58 <cmd> ... F7` (7D = non-commercial ID), max 32 data bytes per message:

| Cmd | Request | Reply |
| --- | --- | --- |
| 01 | hello | 41 fw_major fw_minor layout size_lo size_hi features (bit 0 Hold mode, bit 1 Sequencer pages, bit 2 Follow master, bit 3 muted steps; also copies live settings to the work buffer) |
| 02 | read off_lo off_hi len | 42 off_lo off_hi len data... |
| 03 | write off_lo off_hi len data... (work buffer) | 43 off_lo off_hi status |
| 04 | apply (validate work buffer, make it live, LEDs update) | 44 status |
| 05 | save (live settings to flash) | 45 status |
| - | sent by Knobix alone after a change on the keys | 46 flags (bit 0 changed, bit 1 saved); apply is refused until the settings are read again |
| - | sent by Knobix alone on a Sequencer page | 47 page pads bar octave (what the page shows) |

Status 0 = OK, 1 = error. The configurator reads/writes in 32-byte chunks, waits for each reply,
previews with apply after every edit, and saves only on Save.

## Known limits / ideas for later

- The 17th LED (light bar) stays white: driving its pins disturbed the key LEDs (`cybrix16.c` sets them).
- USB/MIDI name is fixed at build time ("Knobix").
- USB VID/PID are still those of the stock Cybrix 16 (0x5343 / 0x0080); an own pair from pid.codes is planned.
- Toggle states are not kept between power cycles; only FX CCs are reset at start.
- Recording on the pads keeps notes and velocity, not note length (one gate for the whole sequence).

## License

GPL-2.0-or-later, like QMK. See [LICENSE](LICENSE).
