# Knobix v1.4: firmware + web configurator

Firmware v1.4 keeps its settings (actions, CC numbers, colours, pages, knob pushes, FX group)
in the keyboard's memory. `knobix-configurator-v1.4.1.html` edits them over USB MIDI (SysEx), in Chrome or Edge.

## 1. Flash firmware v1.4 (once)
Same steps as before with QMK Toolbox: open `firmware/knobix_v1.4.1.bin (firmware 1.4)`, unplug, hold the top-left key
while plugging in, click Flash. After flashing, Knobix starts with the factory layout of v1.2.

## 2. Open the configurator
1. Plug Knobix into the computer (not the MPC).
2. Double-click `knobix-configurator-v1.4.1.html`: it opens in your browser. Use Chrome or Edge
   (on a Mac, right-click > Open With > Google Chrome if Safari opens it).
3. Click **Connect Knobix**, then **Allow** when Chrome asks to use MIDI devices.
4. If Chrome shows no prompt or refuses: open `chrome://settings/content/midiDevices`
   and allow it, then reload the page.

## 3. Saved setups
Setups are kept as .json files in the `saved configuration` folder next to the configurator.
`Knobix Factory v1.4.json` is the factory setup. The first time, in Backup & restore, click
**Choose the folder** and pick `saved configuration` (or the `configurator` folder itself):
Chrome remembers it. Name a setup, click **Save in "saved configuration"**; click **Load** to bring one back.

## 4. Keyboard name
Click **Rename** next to the keyboard name, then **Save to Knobix**: the name is stored in the keyboard,
so several Knobix can be told apart (a list appears when more than one is plugged in).
The MPC and the Mac still list every unit as "Knobix" (USB name).

## 5. Test checklist
- Header shows "Knobix · firmware 1.4".
- Click a key: change its CC, its colours or switch it to FX. The real keyboard LEDs change at once.
- Press a key or turn a knob on Knobix: the configurator selects that control.
- Add a page (up to 5) / delete one; push the small knobs on Knobix to check paging.
- Big knob: tick the FX of the group, then push the big knob on Knobix.
- Click **Save to Knobix**, unplug, plug back in: the settings are still there.
- Unplugging without saving brings back the last saved settings.
- Backup & restore: export a .json file, import it back, reset to factory.

## SysEx protocol (for reference)
`F0 7D 4B 58 <cmd> ... F7` (7D = non-commercial ID). 01 hello, 02 read, 03 write, 04 apply, 05 save.
Settings block: 320 bytes (304 + 16 for the name), all values 0..127. See the top of `keymap.c`.
