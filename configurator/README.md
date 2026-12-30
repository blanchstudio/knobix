# Knobix v1.5: firmware + web configurator

Knobix keeps its settings and sequences in the keyboard's memory. `knobix-configurator-v1.5.html` edits them over
USB MIDI (SysEx), in Chrome or Edge.

## 1. Save your setup (when updating)
Updating from v1.4.1 or older resets the keyboard to the factory setup, and this configurator cannot read a keyboard that
still runs v1.4. Save the setup with the [v1.4.1 configurator](https://github.com/blanchstudio/knobix/releases/download/v1.4.1/knobix-configurator-v1.4.1.html) first (Backup & restore).

## 2. Flash firmware v1.5 (once)
In QMK Toolbox: open `firmware/knobix_v1.5.bin`, unplug, hold the top-left key while plugging in, click Flash.

## 3. Open the configurator
1. Plug Knobix into the computer (not the External Device).
2. Open `knobix-configurator-v1.5.html` in Chrome or Edge (on a Mac, right-click > Open With > Google Chrome if Safari opens it).
3. Click **Connect**, then **Allow** when Chrome asks to use MIDI devices.
4. If Chrome shows no prompt or refuses: open `chrome://settings/content/midiDevices`, allow it, then reload the page.

## 4. Setups
The Setups panel, on the left of Controls, saves the whole keyboard (keys, pages, sequences) as a .json file and loads it
back. **Open file…** loads any setup, also those of v1.3 and v1.4. **Open…** picks the `saved configuration` folder once;
Chrome remembers it. After loading, click **Save** to keep the setup in Knobix.

## 5. Sequences
The Sequences tab holds the sequences of Knobix and a library folder on your computer. Put a sequence on a key or on a
page. **Play** previews it and, with **Clock to Knobix** on, sends the MIDI clock to the keyboard.

The protocol is described in the README at the root and at the top of `keymap.c`.
