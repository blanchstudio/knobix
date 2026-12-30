const { chromium } = require('playwright');
const { spawn } = require('child_process');
const readline = require('readline');
(async () => {
  const dev = spawn(require('path').resolve(__dirname, '../sim/dev'));
  const rl = readline.createInterface({ input: dev.stdout });
  let waiter = null; rl.on('line', l => { if (waiter) { const w = waiter; waiter = null; w(l); } });
  let q = Promise.resolve();
  const cmd = (s) => (q = q.then(() => new Promise(r => { waiter = r; dev.stdin.write(s + '\n'); })));
  const browser = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome' });
  const page = await browser.newPage({ viewport: { width: 1360, height: 950 } });
  page.on('pageerror', e => console.log('PAGEERR', e.message));
  await page.exposeFunction('__toDev', async (hex) => {
    const out = await cmd('S ' + hex);
    const bytes = out.slice(2).trim().split(' ').filter(Boolean).map(h => parseInt(h, 16));
    const msgs = []; let cur = [];
    for (const b of bytes) { if (b === 0xF0) cur = [b]; else if (cur.length) { cur.push(b); if (b === 0xF7) { msgs.push(cur); cur = []; } } }
    return msgs;
  });
  await page.exposeFunction('__reboot', async () => { await cmd('R'); });
  await page.addInitScript(() => {
    const ins = new Map(), outs = new Map(); let gen = 0;
    function mk() {
      gen++; const g = gen;
      const inp = { name: 'Knobix', state: 'connected', onmidimessage: null, open: async () => {} };
      const out = { name: 'Knobix', state: 'connected', open: async () => {}, send(arr) {
        if (out.state !== 'connected') return;
        const hex = arr.map(b => b.toString(16).padStart(2, '0')).join(' ');
        window.__toDev(hex).then(msgs => msgs.forEach(m => {
          const give = () => { for (let k = 0; k < (window.__dup || 1); k++) inp.onmidimessage && inp.onmidimessage({ data: new Uint8Array(m) }); };
          // __slowName: a name reply (16 bytes) that comes too late lands just before the reply to the first settings read
          if (window.__slowName && m[4] === 0x42 && m[7] === 16) { window.__late = m; return; }
          if (window.__slowName && window.__late && m[4] === 0x42 && m[5] === 0 && m[6] === 0 && m[7] === 32) {
            const late = window.__late; window.__late = null; window.__slowName = false;
            inp.onmidimessage && inp.onmidimessage({ data: new Uint8Array(late) });
          }
          if (window.__oldFw && m[4] === 0x41) m = [...m.slice(0, 10), 0xF7]; // firmware without the features byte
          give();
        }));
      } };
      ins.set('i' + g, inp); outs.set('o' + g, out); return { inp, out };
    }
    let cur = mk();
    window.__push = (m) => { if (cur.inp.state === 'connected' && cur.inp.onmidimessage) cur.inp.onmidimessage({ data: new Uint8Array(m) }); };
    const access = { inputs: ins, outputs: outs, onstatechange: null };
    window.__unplug = () => { cur.inp.state = cur.out.state = 'disconnected'; access.onstatechange && access.onstatechange({}); };
    window.__replug = async () => { await window.__reboot(); cur = mk(); access.onstatechange && access.onstatechange({}); };
    window.__second = () => mk();
    navigator.requestMIDIAccess = async () => access;
    // in-memory folder
    const files = new Map([['Knobix Factory v1.4.json', '{"knobix":2,"name":"x","settings":null}']]);
    const dir = { name: 'saved configuration', kind: 'directory',
      async *entries() { for (const n of files.keys()) yield [n, { kind: 'file' }]; },
      async getFileHandle(n, o) { if (!files.has(n) && !(o && o.create)) throw new Error('nf'); return { getFile: async () => ({ text: async () => files.get(n) }), createWritable: async () => { let t = ''; return { write: async x => { t += x; }, close: async () => { files.set(n, t); } }; } }; },
      async getDirectoryHandle() { return dir; }, queryPermission: async () => 'granted', requestPermission: async () => 'granted' };
    window.showDirectoryPicker = async () => dir; window.__cfgPicker = window.showDirectoryPicker; window.__files = files;
  });
  await page.goto('file://' + require('path').resolve(__dirname, process.env.CONFIGURATOR || '../../configurator/knobix-configurator.html'));
  const ok = (c, t) => { console.log((c ? 'OK   ' : 'FAIL ') + t); if (!c) process.exitCode = 1; };
  await page.click('[data-act=connect]'); await page.waitForSelector('aside');

  /* bytes Knobix sends by itself (the keys were used) */
  const dv = async (s) => { const o = await cmd(s); const b = o.slice(1).trim().split(' ').filter(Boolean).map(h => parseInt(h, 16)); let cur = null;
    for (const x of b) { if (x === 0xF0) cur = [x]; else if (cur) { cur.push(x); if (x === 0xF7) { await page.evaluate(m => window.__push(m), cur); cur = null; } } } return o.trim(); };
  const leds = async () => (await cmd('L')).trim().split(' ').slice(1);
  const tap = async (k) => { await dv('K ' + k); await dv('T 60'); await dv('U ' + k); await dv('T 60'); await page.waitForTimeout(500); };
  const pick = async (a, v) => { await page.click(`[data-dd=${a}]`); await page.click(`.pop [data-v^="${a}|"][data-v$="|${v}"]`); await page.waitForTimeout(100); };
  const cells = () => page.$$eval('#sgrid [data-act=cell][aria-pressed=true]', e => e.map(x => x.getAttribute('aria-label')).join(' | '));
  const saveTxt = () => page.textContent('#save');
  await dv('T 2000');
  // make page 2 a Sequencer page
  await page.click('[data-act=page][data-v="1"]'); await page.click('[data-v=k4]');
  await page.click('[data-act=pagetype][data-v=seq]'); await page.click('[data-act=dlgYes]'); await page.waitForTimeout(500);
  ok(/Sequence 1/.test(await page.textContent('aside.insp h2')), 'page 2 is a Sequencer page with a new sequence');
  ok(await page.$$eval('.kb .key', k => k.map(x => x.textContent).join()) === Array.from({ length: 16 }, (_, i) => i + 1).join(), '16 steps on the drawing, no FX');
  await pick('pgroot', 2); await pick('pgoct', 3); await pick('pgscale', 1); await pick('seqch', 6); await page.waitForTimeout(600);
  if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT + '-page.png' });
  await dv('P 1'); await dv('Q 1'); await dv('T 500');
  ok((await leds()).every(x => x === '5,5,5'), 'Knobix shows 16 empty steps');
  const n = await dv('K 0'); ok(n === 'O 96 32 58', 'first step: root D, octave 3, channel 7 as set in the configurator: ' + n);
  await dv('T 60'); await dv('E 0 1'); await dv('T 300'); await dv('U 0'); await page.waitForTimeout(500);
  ok(/E3/.test(await page.textContent('.kb .key')), 'the step made on Knobix is on the drawing'); ok(/Save\d/.test(await saveTxt()), 'and waits for a save: ' + await saveTxt());
  // the drawing follows Steps and Pads: root D, octave 3, major
  const drawn = () => page.$$eval('.kb .key', k => k.map(x => x.textContent));
  await dv('P 2'); await dv('T 40'); await dv('Q 2'); await dv('T 400'); await page.waitForTimeout(300);
  let dr = await drawn(); ok(dr[12] === 'D3' && dr[13] === 'E3' && dr[11] === 'D4' && dr[0] === 'B4', 'Pads on Knobix: the drawing has the lowest note at the bottom left: ' + dr.join(' '));
  const names = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']; let match = true;
  for (let i = 0; i < 16; i++) { const r = await dv('K ' + i); await dv('U ' + i); const n = parseInt(r.split(' ')[2], 16); if (names[n % 12] + (Math.floor(n / 12) - 1) !== dr[i]) match = false; }
  ok(match, 'each key of the drawing has the note that Knobix sends');
  for (let i = 0; i < 5; i++) await dv('E 2 0'); await dv('T 60'); await page.waitForTimeout(500); dr = await drawn(); ok(dr[12] === 'G3', 'root changed on Knobix: G3 at the bottom left: ' + dr[12]);
  if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT + '-pads.png' });
  await dv('E 0 0'); await dv('T 60'); await page.waitForTimeout(300); ok((await drawn())[12] === 'G2', 'the octave of the pads too: ' + (await drawn())[12]); await dv('E 0 1');
  for (let i = 0; i < 5; i++) await dv('E 2 1'); await dv('T 400');
  await page.click('[data-act=pageview][data-v="0"]'); ok((await drawn())[0] === 'E3', 'the switch shows the steps'); await page.click('[data-act=pageview][data-v="1"]'); ok((await drawn())[12] === 'D3', 'and the pads');
  await dv('K 13'); await dv('U 13'); // the next step placed takes this note: E3
  await dv('P 2'); await dv('T 40'); await dv('Q 2'); await dv('T 400'); await page.waitForTimeout(300); ok((await drawn())[0] === 'E3', 'back to Steps on Knobix: the drawing follows');
  // editor open while the keys are used
  await page.click('[data-act=sqopen]'); ok(await cells() === 'Step 1, E3', 'the editor shows it: ' + await cells());
  await tap(6); await tap(9); ok(await cells() === 'Step 1, E3 | Step 7, E3 | Step 10, E3', 'live: ' + await cells());
  const muted = () => page.$$eval('#sgrid [data-act=lane][data-v=mute][aria-pressed=true]', e => e.map(x => +x.dataset.i));
  await tap(6); ok(await cells() === 'Step 1, E3 | Step 7, E3 | Step 10, E3' && (await muted()).join() === '6', 'muted on the keys: the note stays in the editor: ' + await muted());
  await page.click('#sgrid [data-act=lane][data-v=mute][data-i="6"]'); await page.click('#sgrid [data-act=lane][data-v=mute][data-i="9"]'); await page.waitForTimeout(600); await dv('T 1000'); { const l = await leds(); ok(new Set(l[9].split(',')).size === 1 && l[9] !== '5,5,5' && new Set(l[6].split(',')).size > 1, 'muted in the editor: grey on Knobix: ' + l[9] + ' / ' + l[6]); }
  if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT + '-mute.png' });
  await page.click('#sgrid [data-act=lane][data-v=mute][data-i="9"]'); await page.waitForTimeout(500);
  await dv('K 6'); await dv('P 0'); await dv('Q 0'); await dv('U 6'); await dv('T 60'); await page.waitForTimeout(500); ok(await cells() === 'Step 1, E3 | Step 10, E3', 'deleted on the keys');
  await dv('T 1000'); await dv('E 1 1'); await dv('T 60'); await page.waitForTimeout(500); ok((await page.$$('.bthumb:not(.add)')).length === 2, 'a bar added on Knobix');
  if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT + '-editor.png' });
  // editor -> Knobix
  await page.click('#sgrid [data-act=cell][data-i="3"][data-v="0"]'); await page.waitForTimeout(500); await dv('T 1000');
  ok((await leds())[3] !== '5,5,5', 'a step drawn in the editor is lit on Knobix');
  await dv('K 3'); const p = await dv('E 1 1'); await dv('U 3'); await dv('T 60'); await page.waitForTimeout(500); ok(/96 32 7C/.test(p), 'and can be changed there: ' + p);
  await page.keyboard.press('Control+z'); await page.waitForTimeout(500); await dv('K 3'); const u2 = await dv('E 1 1'); await dv('T 300'); await dv('U 3'); await dv('T 60'); await page.waitForTimeout(500);
  ok(/96 32 7C/.test(u2), 'undo in the editor takes back what the keys did: ' + u2);
  // both at the same time
  await page.click('#sgrid [data-act=cell][data-i="5"][data-v="2"]'); await dv('K 12'); await dv('T 60'); await dv('U 12'); await page.waitForTimeout(900); await dv('T 1000');
  const L = await leds(), C = await cells(); ok(/Step 13/.test(C) && L[12] !== '5,5,5' && /Step 6,/.test(C) === (L[5] !== '5,5,5'), 'keys and editor together: both sides show the same: ' + C);
  // save with the big knob
  await dv('T 500'); await dv('P 2'); await dv('T 40'); await dv('Q 2'); await dv('T 80'); await dv('P 2'); await dv('Q 2'); await dv('T 60'); await page.waitForTimeout(600);
  ok(await saveTxt() === 'Saved', 'double click on Knobix: the editor shows Saved: ' + await saveTxt()); const kept = await cells();
  await page.evaluate(() => window.__unplug()); await page.evaluate(() => window.__replug()); await page.waitForTimeout(3500);
  ok(await cells() === kept && await saveTxt() === 'Saved', 'same steps after a power cycle');
  // played away from the computer, then plugged back with unsaved edits in the editor
  await page.click('#sgrid [data-act=cell][data-i="8"][data-v="4"]'); await page.waitForTimeout(500); const mine = await cells();
  await page.evaluate(() => window.__unplug()); await cmd('R'); await cmd('T 2000'); await cmd('K 15'); await cmd('T 60'); await cmd('U 15'); await cmd('T 500');
  await cmd('P 2'); await cmd('T 40'); await cmd('Q 2'); await cmd('T 80'); await cmd('P 2'); await cmd('Q 2'); await cmd('T 2000');
  await page.evaluate(() => window.__replug()); await page.waitForTimeout(3500);
  const back = await cells(); ok(/Step 16/.test(back) && !/Step 9,/.test(back), 'saved live: the version of Knobix is shown: ' + back);
  await page.click('#toast button'); await page.waitForTimeout(500); ok(await cells() === mine, 'and the one of the editor can be taken back');
  await page.click('[data-act=save]'); await page.waitForTimeout(800);
  // assign to a key as well, with another channel
  await page.click('[data-act=sqassign]'); await page.click('[data-act=page][data-v="0"]'); await page.click('[data-v=k5]'); await page.waitForTimeout(300); await pick('seqch', 2);
  ok(/Page 2 plays it on channel 7/.test(await page.textContent('aside.insp')), 'a warning when the channels differ');
  await page.click('[data-act=tab][data-v=seqs]'); ok(/Page 2/.test(await page.textContent('.sqitem')) && /K6/.test(await page.textContent('.sqitem')), 'the list names the key and the page');
  // assign to a whole page from the editor
  await page.click('[data-act=pop][data-v=sqadd]'); await page.click('.pop [data-act=sqnew]'); await page.click('[data-act=sqassign]'); await page.click('[data-act=page][data-v="2"]'); await page.click('[data-act=assignpage]'); await page.click('[data-act=dlgYes]'); await page.waitForTimeout(500);
  ok(/Sequence 2/.test(await page.textContent('aside.insp h2')), 'a sequence put on a page from the editor');
  await page.click('[data-act=pagetype][data-v=ctl]'); await page.waitForTimeout(400); ok(/CC 78/.test(await page.textContent('.kb')), 'back to Controls: the keys are back');
  // setup file
  await page.click('[data-act=pickdir]'); await page.waitForTimeout(300); await page.fill('input[data-act=setupname]', 'Seq rig'); await page.dispatchEvent('input[data-act=setupname]', 'change'); await page.click('[data-act=export]'); await page.waitForTimeout(400);
  await page.click('[data-act=reset]'); await page.click('[data-act=dlgYes]'); await page.waitForTimeout(400); await page.click('[data-act=loadfile][data-v="Seq rig.json"]'); await page.click('[data-act=dlgYes]'); await page.waitForTimeout(500);
  await page.click('[data-act=page][data-v="1"]'); ok(/Sequence 1/.test(await page.textContent('aside.insp h2')), 'the page is kept in a setup file');
  await page.click('[data-act=save]'); await page.waitForTimeout(1200); ok(await saveTxt() === 'Saved', 'saved');
  // older firmware
  await page.evaluate(() => window.__unplug()); await page.evaluate(() => { window.__oldFw = true; return window.__replug(); }); await page.waitForTimeout(3500);
  await page.click('[data-act=page][data-v="2"]'); await page.click('[data-v=k4]'); await page.click('[data-act=pagetype][data-v=seq]');
  ok(/firmware/.test(await page.textContent('#toast')), 'older firmware: Sequencer page refused with a message');
  await browser.close(); dev.kill();
})();
