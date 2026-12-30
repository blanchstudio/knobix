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
  await page.exposeFunction('__clk', async (b) => { const o = (await cmd('S ' + b.toString(16))) + ' ' + (await cmd('T 16')).slice(1); const x = o.slice(1).trim().split(' ').filter(Boolean).map(h => parseInt(h, 16)); const l = [];
    for (let i = 0; i < x.length;) { const n = x[i] === 0xF0 ? x.indexOf(0xF7, i) - i + 1 : 3; l.push(x.slice(i, i + n)); i += n; } return l; });
  await page.exposeFunction('__reboot', async () => { await cmd('R'); });
  await page.addInitScript(() => {
    const ins = new Map(), outs = new Map(); let gen = 0;
    function mk() {
      gen++; const g = gen;
      const inp = { name: 'Knobix', state: 'connected', onmidimessage: null, open: async () => {} };
      const out = { name: 'Knobix', state: 'connected', open: async () => {}, send(arr, at) {
        if (arr[0] >= 0xF8) { setTimeout(() => { if (out.state !== 'connected') return; window.__rt.push([arr[0], at]);
          window.__rtq = (window.__rtq || Promise.resolve()).then(() => window.__clk(arr[0])).then(l => l.forEach(deliver)); }, Math.max(0, at - performance.now())); return; }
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
    window.__rt = []; window.__notes = [];
    const deliver = (m) => { if ((m[0] & 0xE0) === 0x80) window.__notes.push(m); window.__push(m); };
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


  /* the simulated keyboard lives in real time: everything Play sends goes to it, its notes come back */
  const say = async (o) => { const b = o.slice(1).trim().split(' ').filter(Boolean).map(h => parseInt(h, 16)); let i = 0; const l = [];
    while (i < b.length) { const n = b[i] === 0xF0 ? b.indexOf(0xF7, i) - i + 1 : 3; l.push(b.slice(i, i + n)); i += n; } if (l.length) await page.evaluate(m => m.forEach(x => window.__push(x)), l); return o.trim(); };
  const dv = async (s) => say(await cmd(s));
  await dv('T 2000');
  await page.click('[data-act=page][data-v="1"]'); await page.click('[data-v=k4]'); await page.click('[data-act=pagetype][data-v=seq]'); await page.click('[data-act=dlgYes]'); await page.waitForTimeout(500);
  await dv('P 1'); await dv('Q 1'); await dv('T 500');
  await page.evaluate(() => { window.__voices = []; const s = OscillatorNode.prototype.start; OscillatorNode.prototype.start = function (t) { window.__voices.push(this.frequency.value); return s.call(this, t); }; });
  const heard = () => page.evaluate(() => window.__voices.splice(0).length / 2); // the bass has 2 oscillators
  await dv('K 0'); ok(await heard() === 1, 'a step placed on Knobix is heard on the computer'); await dv('T 300'); await dv('U 0');
  await dv('K 8'); await dv('T 300'); await dv('U 8'); await page.waitForTimeout(500); await heard();
  // launch the page (big knob held + a key), then Play
  await dv('P 2'); await dv('K 5'); await dv('U 5'); await dv('Q 2'); await dv('T 500');
  await page.click('[data-act=sqopen]'); await page.fill('[data-act=sqbpm]', '150'); await page.dispatchEvent('[data-act=sqbpm]', 'change'); await page.waitForTimeout(400);
  await page.evaluate(() => { window.__rt = []; });
  await page.click('[data-act=sqplay]'); await page.waitForTimeout(5200);
  let rt = await page.evaluate(() => window.__rt.slice());
  ok(rt[0][0] === 0xFA && rt.slice(1).every(x => x[0] === 0xF8), 'Start, then only clocks');
  const f8 = rt.filter(x => x[0] === 0xF8).map(x => x[1]), gaps = f8.slice(1).map((t, i) => t - f8[i]), avg = (f8[f8.length - 1] - f8[0]) / (f8.length - 1), worst = Math.max(...gaps.map(g => Math.abs(g - 60000 / 150 / 24)));
  ok(Math.abs(avg - 16.667) < 0.05 && worst < 3, `24 clocks per beat at 150 BPM: ${avg.toFixed(3)} ms on average, worst gap error ${worst.toFixed(2)} ms`);
  const notes = await page.evaluate(() => window.__notes.slice()); const ons = notes.filter(n => (n[0] & 0xF0) === 0x90);
  ok(ons.length >= 5 && ons.every(n => n[0] === 0x90), 'Knobix plays its page with this clock: ' + ons.length + ' notes');
  const h = await heard(); ok(h >= ons.length - 1 && h <= ons.length + 1, 'each note is heard once, not twice: ' + h + ' for ' + ons.length);
  await page.click('[data-act=tab][data-v=edit]'); ok(!!(await page.$('header [data-act=sqplay], #hdr [data-act=sqplay]')), 'Stop is reachable from Controls'); await page.click('#hdr [data-act=sqplay]'); await page.waitForTimeout(400);
  rt = await page.evaluate(() => window.__rt.slice()); ok(rt[rt.length - 1][0] === 0xFC && rt.filter(x => x[0] === 0xFC).length === 1, 'Stop is the last message');
  await page.waitForTimeout(300); const c0 = (await page.evaluate(() => window.__rt.length)); await page.waitForTimeout(400); ok(await page.evaluate(() => window.__rt.length) === c0, 'no clock while stopped');
  // record the pads with the clock of Play, and see it in the editor
  await page.click('[data-act=tab][data-v=seqs]'); await dv('T 600'); await dv('P 2'); await dv('T 1010'); await dv('Q 2'); await page.waitForTimeout(200);
  await page.click('[data-act=sqplay]'); await page.waitForTimeout(800);
  await dv('K 12'); await dv('K 10'); await dv('K 5'); await page.waitForTimeout(300); await dv('U 12'); await dv('U 10'); await dv('U 5'); await page.waitForTimeout(1200);
  const wide = await page.$$eval('#sgrid [data-act=cell][aria-pressed=true]', e => e.map(x => x.getAttribute('aria-label')).filter(x => !/Step (1|9),/.test(x)));
  ok(wide.length === 3 && new Set(wide.map(x => x.split(',')[0])).size === 1 && wide.some(x => /D#3|Eb3/.test(x)), 'a chord recorded with Play is in the grid, past the octave: ' + wide.join(' | '));
  ok((await page.getAttribute('[data-act=sqchord]', 'aria-pressed')) === 'true', 'chords are switched on');
  if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT + '-rec.png' });
  await page.click('[data-act=sqplay]'); await page.waitForTimeout(500);
  // Follow master: Play is enough, no tap on Knobix
  await dv('T 600'); await page.click('[data-act=tab][data-v=edit]'); await page.click('[data-act=page][data-v="1"]'); await page.click('[data-act=launch][data-v="follow:16"]'); await page.waitForTimeout(600);
  ok((await page.getAttribute('[data-act=launch][data-v="follow:16"]', 'aria-pressed')) === 'true', 'Follow master switched on for the page');
  if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT + '-follow.png' });
  await page.click('[data-act=tab][data-v=seqs]'); await page.evaluate(() => { window.__notes.length = 0; window.__voices = []; });
  await page.click('[data-act=sqplay]'); await page.waitForTimeout(1700); await page.click('[data-act=sqplay]'); await page.waitForTimeout(400);
  const fo = (await page.evaluate(() => window.__notes.slice())).filter(n => (n[0] & 0xF0) === 0x90).length, fh = await heard(); ok(fo >= 3 && Math.abs(fh - fo) <= 1, 'Play alone starts it, each note heard once: ' + fh + ' for ' + fo);
  await page.click('[data-act=tab][data-v=edit]'); await page.click('[data-act=launch][data-v="follow:0"]'); await page.waitForTimeout(600);
  await page.click('[data-act=tab][data-v=seqs]'); await page.evaluate(() => { window.__notes.length = 0; }); await page.click('[data-act=sqplay]'); await page.waitForTimeout(1200); await page.click('[data-act=sqplay]'); await page.waitForTimeout(400);
  ok(!(await page.evaluate(() => window.__notes.slice())).some(n => (n[0] & 0xF0) === 0x90), 'switched off: Knobix waits for a tap again');
  // clock off
  await page.click('[data-act=tab][data-v=seqs]'); await page.click('label:has([data-act=pvclock])'); await page.evaluate(() => { window.__rt = []; window.__voices = []; });
  await page.click('[data-act=sqplay]'); await page.waitForTimeout(1500); ok(await page.evaluate(() => window.__rt.length) === 0 && await heard() >= 2, 'switched off: no clock, the editor is heard as before');
  await page.click('label:has([data-act=pvclock])'); await page.waitForTimeout(2200); rt = await page.evaluate(() => window.__rt.slice()); ok(rt.length > 10 && rt[0][0] === 0xFA, 'switched on while playing: starts with the next bar');
  await page.evaluate(() => window.__unplug()); await page.waitForTimeout(500); const n1 = await page.evaluate(() => window.__rt.length); await page.waitForTimeout(500);
  ok(await page.evaluate(() => window.__rt.length) === n1, 'unplugged while playing: nothing more is sent'); await page.click('[data-act=sqplay]');
  await browser.close(); dev.kill();
})();
