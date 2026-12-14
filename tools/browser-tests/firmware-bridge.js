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
    window.showDirectoryPicker = async () => dir; window.__files = files;
  });
  await page.goto('file://' + require('path').resolve(__dirname, process.env.CONFIGURATOR || '../../configurator/knobix-configurator.html'));
  await page.click('[data-act=connect]'); await page.waitForSelector('aside');
  console.log('status online:', await page.textContent('#status'));
  // rename
  await page.click('[data-act=rename]'); await page.fill('#nameIn', 'Live Rig A'); await page.click('[data-act=nameOk]');
  await page.click('[data-act=save]'); await page.waitForTimeout(1500);
  console.log('after rename+save:', await page.textContent('#status'), '|', await page.textContent('#save'));
  // unplug -> stays in editor with No keyboard
  await page.evaluate(() => window.__unplug()); await page.waitForTimeout(300);
  console.log('offline:', await page.textContent('#status'), '| editor still shown:', !!(await page.$('aside')), '| save disabled:', await page.$eval('#save', b => b.disabled));
  await page.screenshot({ path: 'offline.png' });
  // edit while offline, then replug -> auto reconnect keeps edits
  await page.click('[data-v=k6]'); await page.click('[data-act=type][data-v=fx]');
  // after a replug Chrome can deliver each reply twice (old and new port): the configurator must cope
  await page.evaluate(() => { window.__dup = 2; window.__slowName = true; return window.__replug(); }); await page.waitForTimeout(3500);
  console.log('back:', await page.textContent('#status'), '|', await page.textContent('#save'));
  console.log('dev led k6 (should be red fx):', (await cmd('L')).split(' ')[7]);
  // backup folder
  await page.click('[data-act=tab][data-v=backup]');
  await page.click('[data-act=pickdir]'); await page.waitForTimeout(300);
  await page.fill('input[data-act=setupname]', 'Saturday gig'); await page.dispatchEvent('input[data-act=setupname]', 'change');
  await page.click('[data-act=export]'); await page.waitForTimeout(400);
  console.log('folder files:', await page.evaluate(() => [...window.__files.keys()]));
  await page.screenshot({ path: 'backup.png' });
  await page.click('[data-act=loadfile][data-v="Saturday gig.json"]'); await page.click('[data-act=dlgYes]');
  console.log('after load, screen has aside:', !!(await page.$('aside')));
  // two devices -> picker
  await page.click('[data-act=disconnect]');
  await page.evaluate(() => window.__second());
  await page.click('[data-act=connect]'); await page.waitForTimeout(2500);
  console.log('picker:', await page.$$eval('[data-act=pick]', b => b.map(x => x.textContent)));
  await page.screenshot({ path: 'picker.png' });
  await browser.close(); dev.kill();
})();
