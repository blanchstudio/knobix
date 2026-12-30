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
        (window.__lag ? (window.__q = (window.__q || Promise.resolve()).then(() => new Promise(r => setTimeout(r, window.__lag)))).then(() => window.__toDev(hex)) : window.__toDev(hex)).then(msgs => msgs.forEach(m => {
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


  /* the configurator is used while the pads are recorded: nothing may be lost on either side */
  const dv = async (s) => { const o = await cmd(s); const b = o.slice(1).trim().split(' ').filter(Boolean).map(h => parseInt(h, 16)); let cur = null;
    for (const x of b) { if (x === 0xF0) cur = [x]; else if (cur) { cur.push(x); if (x === 0xF7) { await page.evaluate(m => window.__push(m), cur); cur = null; } } } return o.trim(); };
  const pick = async (a, v) => { await page.click(`[data-dd=${a}]`); await page.click(`.pop [data-v^="${a}|"][data-v$="|${v}"]`); };
  const pool = async () => { const o = (await cmd('S f0 7d 4b 58 02 20 03 20 f7')).slice(1).trim().split(' ').map(h => parseInt(h, 16)); return o.slice(8, -1); };
  const cells = () => page.$$eval('#sgrid [data-act=cell][aria-pressed=true]', e => e.map(x => x.getAttribute('aria-label')).join(' | '));
  await dv('T 2000');
  await page.click('[data-act=page][data-v="1"]'); await page.click('[data-v=k4]'); await page.click('[data-act=pagetype][data-v=seq]'); await page.click('[data-act=dlgYes]'); await page.waitForTimeout(500);
  await dv('P 1'); await dv('Q 1'); await dv('T 500'); await page.click('[data-act=sqopen]');
  await page.evaluate(() => { window.__lag = 4; }); // a real keyboard answers in a few ms
  await dv('P 2'); await dv('T 1010'); await dv('Q 2'); await dv('S fa');
  const clocks = async (n) => { for (let i = 0; i < n; i++) { await dv('S f8'); await dv('T 20'); } };
  await clocks(3);
  await dv('K 12'); await dv('T 50'); await dv('U 12'); await pick('sqroot', 5); await page.waitForTimeout(1500);
  ok((await pool())[25] === 5, 'root changed in the editor just after a recorded note: Knobix has it: ' + (await pool())[25]);
  ok(/^Step 1, F2$/.test(await cells()), 'and the editor shows both: ' + await cells());
  // notes keep coming while the editor is used
  await pick('sqscale', 1);
  for (let i = 0; i < 12; i++) { await clocks(6); await dv('K 13'); await dv('T 45'); await dv('U 13'); if (i === 3) await pick('sqoct', 3); if (i === 7) await pick('sqlen', 12); await page.waitForTimeout(60); }
  await page.waitForTimeout(1500); const p = await pool(); ok(p[26] === (1 | 3 << 3) && p[18] === 12, 'scale, octave and length changed during a busy recording: kept: ' + [p[26], p[18]]);
  const r = (await dv('K 12')); await dv('T 50'); await dv('U 12'); ok(/90 35/.test(r) , 'the pads play in the new key: F, one octave up: ' + r);
  const n = (await cells()).split('|').length; ok(n >= 8, 'and the recorded notes are all there: ' + n);
  await page.waitForTimeout(800); await dv('T 100'); await page.waitForTimeout(500);
  const L1 = await cells(); await page.evaluate(() => window.__unplug()); await cmd('P 2'); await cmd('T 40'); await cmd('Q 2'); await cmd('T 60'); await cmd('P 2'); await cmd('Q 2'); await page.evaluate(() => window.__replug()); await page.waitForTimeout(4500);
  ok(await cells() === L1, 'the editor and Knobix hold the same sequence');
  await browser.close(); dev.kill();
})();
