# Changelog

## v1.4

- Each Mute key of rows 2-3 can have its own "on" colour ("This key when on"); "Every page key when on" stays the default.
- Configurator: **Reconnect** button while no keyboard is linked; reconnection no longer stops on "Read refused at 0"
  (each reply is matched to its request); colour edits switch the LED preview to Idle or Active.
- v1.3 settings are kept when flashing v1.4 (converted at power-up). The configurator still works with firmware 1.3.
- Factory setup "Knobix Factory v1.4" (same layout as v1.3).

## v1.3
Released 2026-12-13.

- Settings stored in the keyboard (EEPROM), edited by the web configurator over USB MIDI SysEx (Chrome / Edge).
- Any key can be Mute / toggle or FX (Param 1-3 on the three knobs).
- 1 to 5 pages on rows 2-3; each knob push: previous page, next page, FX group or nothing.
- Colours per page and per key, keyboard name stored in the keyboard, named setups saved as .json.
- Factory setup "Knobix Factory v1.3" (same layout as v1.2).

## v1.2
Big knob push = FX group on/off; turning it moves the group together.

## v1.1
5 pages on rows 2 and 3, knob push to change page, everything on MIDI channel 1.

## v1.0
First release: 4 FX keys, 12 mutes, three knobs. USB/MIDI name "Knobix".
