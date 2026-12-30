# Changelog

## v1.5

> **Save your setup before you flash.** Going from v1.4.1 (or older) to v1.5 resets the keyboard to the factory setup.
> The v1.5 configurator, also the one on knobix.io, cannot read a keyboard that still runs v1.4: save the setup with the
> [v1.4.1 configurator](https://github.com/blanchstudio/knobix/releases/download/v1.4.1/knobix-configurator-v1.4.1.html) (download it, open it in Chrome or Edge, tab Backup & restore), flash v1.5, then
> load the file in the v1.5 configurator (Setups, Open file…) and click Save.

**A step sequencer in the keyboard**

- **Sequences:** up to 16 in Knobix (1584 bytes shared), 1 to 8 bars of 1 to 16 steps, notes or chords, 6 scales, 4 velocities,
  slide, octave, chance and conditions (1:2 … 4:4), swing and gate. They follow the MIDI clock of the External Device
  (Start, Stop, Continue, Song Position, 4/4) on their own MIDI channel.
- **Sequencer key:** a third key action beside Toggle and FX. Tap to start at the next bar, beat or at once, tap again to
  stop; loop or once; optional Bank Select and Program Change.
- **Follow master** (launch setting of a key or page): the sequence starts by itself each time the clock master starts.
- **Sequencer page:** a page Type that gives all 16 keys to one sequence, without FX or Toggle.
  - **Steps:** tap an empty key to add a step, tap a step to mute it and again to bring it back with its notes; hold steps
    and click a small knob to delete them; hold steps and turn the knobs for note, velocity, octave and chance.
    Each change is heard at once.
  - **Pads:** one click on the big knob; the keys play the notes of the scale, lowest at the bottom left. The knobs set
    octave, velocity and root note.
  - **Recording:** hold the big knob for 1 second and play: notes go to the nearest 16th. The length of the notes is not kept.
  - Big knob pressed and turned: the whole sequence moves by an octave, also while it plays or records.
  - Double click on the big knob = save in the keyboard. Big knob held + any key = play / stop.
- A sequence can be on keys and on pages at the same time: they share one playback.

**Configurator**

- **Sequences** tab: note grid, chords, velocity / slide / octave / chance / condition / mute lanes, bars, transpose, random,
  undo and redo, preview sound, and a library folder of .json files.
- The editor and the keyboard edit the same sequence: what you do on one shows on the other, live.
- **Clock to Knobix:** Play sends Start, the MIDI clock and Stop to Knobix, to try sequences without an External Device.
- New layout: one settings panel on the right, Setups on the left.

**FX and firmware**

- FX keys have a **Mode**: On/Off (as before) or **Hold** (on from the moment you press until you release; the key
  then stays blue, so the knobs set the effect while it is off; back to red after 30 s without use).
- Firmware about 6,900 bytes smaller than v1.4.1 with all of this: unused QMK light effects and keyboard functions are left out.
- Save writes only what changed.
- From v1.5 on, entering flash mode with the top-left key no longer erases the settings.

**Good to know**

- The v1.5 configurator needs firmware 1.5. Setup files of v1.3 and v1.4 load as they are.
- Going back to an older firmware resets the keyboard to the factory setup as well.
- For developers: settings layout 6, 2000 bytes; SysEx 46 (changed on the keys) and 47 (view of a Sequencer page), see README.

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
