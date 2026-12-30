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
  const led = async (k) => (await cmd('L')).split(' ')[k + 1];
  const RED = '160,0,0', BLUE = '0,0,160', GREEN = '0,160,0';
  await cmd('T 2000');
  await page.click('[data-v=k0]');
  ok(await page.getAttribute('[data-act=fxmode][data-v=toggle]', 'aria-pressed') === 'true', 'an FX key is in On / Off mode by default');
  await page.click('[data-act=fxmode][data-v=hold]'); await page.waitForTimeout(600);
  ok(await page.getAttribute('[data-act=fxmode][data-v=hold]', 'aria-pressed') === 'true' && await page.getAttribute('[data-act=fxmode][data-v=toggle]', 'aria-pressed') === 'false', 'Hold chosen, On / Off no longer');
  if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT });
  const tapOn = await cmd('K 0'); await cmd('T 80'); const tap = await cmd('U 0'); await cmd('T 300');
  ok(tapOn.trim() === 'O B0 66 7F' && tap.trim() === 'O B0 66 00' && await led(0) === BLUE, 'quick tap: on at once, off on release, then blue');
  const down = await cmd('K 0'); await cmd('T 250'); const held = await led(0); const up = await cmd('U 0');
  ok(down.trim() === 'O B0 66 7F' && held === GREEN && up.trim() === 'O B0 66 00' && await led(0) === BLUE, 'held: CC 102 127 and green; released: CC 102 0 and blue');
  await cmd('T 30100'); ok(await led(0) === RED, 'red after 30 s');
  await page.click('[data-act=save]'); await page.waitForTimeout(1000);
  await page.evaluate(() => window.__unplug()); await page.evaluate(() => window.__replug()); await page.waitForTimeout(3500);
  await page.click('[data-v=k0]');
  ok(/Knobix/.test(await page.textContent('#status')) && await page.getAttribute('[data-act=fxmode][data-v=hold]', 'aria-pressed') === 'true', 'Hold read back after a power cycle');
  // setup file
  await page.click('[data-act=pickdir]'); await page.waitForTimeout(300);
  await page.fill('input[data-act=setupname]', 'Hold rig'); await page.dispatchEvent('input[data-act=setupname]', 'change');
  await page.click('[data-act=export]'); await page.waitForTimeout(400);
  await page.click('[data-act=fxmode][data-v=toggle]'); await page.waitForTimeout(400);
  await cmd('K 0'); ok(await led(0) === BLUE && (await cmd('U 0')).trim() === 'O', 'back to On / Off: the FX stays on after the tap');
  await page.click('[data-act=loadfile][data-v="Hold rig.json"]'); await page.click('[data-act=dlgYes]'); await page.waitForTimeout(500);
  await page.click('[data-v=k0]');
  ok(await page.getAttribute('[data-act=fxmode][data-v=hold]', 'aria-pressed') === 'true', 'Hold kept in a saved setup');
  // FX -> Toggle -> FX starts in On / Off mode
  await page.click('[data-act=type][data-v=mute]'); ok(!(await page.$('[data-act=fxmode]')), 'no Mode on a Toggle key');
  await page.click('[data-act=type][data-v=fx]'); ok(await page.getAttribute('[data-act=fxmode][data-v=toggle]', 'aria-pressed') === 'true', 'new FX in On / Off mode');
  // older firmware
  await page.click('[data-act=save]'); await page.waitForTimeout(1000);
  await page.evaluate(() => window.__unplug()); await page.evaluate(() => { window.__oldFw = true; return window.__replug(); }); await page.waitForTimeout(3500);
  await page.click('[data-v=k0]'); await page.click('[data-act=fxmode][data-v=hold]');
  ok(/firmware/.test(await page.textContent('#toast')) && await page.getAttribute('[data-act=fxmode][data-v=hold]', 'aria-pressed') === 'false', 'older firmware: Hold refused with a message');
  await browser.close(); dev.kill();
})();
