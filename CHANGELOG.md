# Changelog

## v1.4.1

- Same firmware as v1.4 (`knobix_v1.4.1.bin` reports firmware 1.4; settings are kept).
- User guide brought up to date with v1.4: pages on rows 2 to 4, bottom row CC 28-31 on every page in the drawings,
  Toggle naming, Idle / Active LEDs, Reconnect, online configurator link.
- Website and README text fixes.

## v1.4

- The bottom row now belongs to the pages: rows 2 to 4 hold 12 keys per page. Factory: the bottom row is CC 28-31 on every page.
- Toggle keys (formerly "Mute / toggle") with the same CC on different pages switch on and off together.
- Each Toggle key of rows 2-4 can have its own "on" colour ("This key when on"); otherwise it uses the "on" page colour, shared by every page.
- Settings block 416 bytes (layout 4). v1.3 settings and setup files are converted: the bottom row is copied to every page
  with its Playing / Muted colours.
- Configurator: **Reconnect** button while no keyboard is linked; reconnection no longer stops on "Read refused at 0"
  (each reply is matched to its request); colour edits switch the LED preview to Idle or Active.
- The configurator v1.4 needs firmware 1.4.
- Factory setup "Knobix Factory v1.4" (bottom row CC 28-31 on every page).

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
