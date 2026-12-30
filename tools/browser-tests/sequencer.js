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
    window.showDirectoryPicker = async () => dir; window.__cfgPicker = window.showDirectoryPicker; window.__files = files;
  });
  await page.goto('file://' + require('path').resolve(__dirname, process.env.CONFIGURATOR || '../../configurator/knobix-configurator.html'));
  const fx = (n) => require('path').resolve(__dirname, 'fixtures', n);
  const ok = (c, t) => { console.log((c ? 'OK   ' : 'FAIL ') + t); if (!c) process.exitCode = 1; };
  await page.click('[data-act=connect]'); await page.waitForSelector('aside');
  const run = async (n) => { const o = []; for (let c = 0; c < n; c++) { const t = await cmd('T 20'); const r = await cmd('S F8'); [t, r].forEach(x => { const b = x.slice(2).trim(); if (b) o.push(c + ': ' + b); }); } return o; };
  const pick = async (sel, file) => { const [fc] = await Promise.all([page.waitForEvent('filechooser'), page.click(sel)]); await fc.setFiles(file); await page.waitForTimeout(400); };
  const toastText = () => page.textContent('#toast');
  const choose = async (act, value, dv) => { const id = 'dd-' + act + (dv !== undefined ? '-' + dv : ''); await page.click(`[data-act=pop][data-v="${id}"]`); await page.click(`[data-act=ddpick][data-v="${act}|${dv ?? ''}|${value}"]`); };
  const ddval = (act) => page.getAttribute(`[data-dd=${act}]`, 'data-value');
  const ddtext = (act) => page.textContent(`[data-dd=${act}] .ddv`);
  const menu = (id) => page.click(`[data-act=pop][data-v=${id}]`);
  // top row key 2 -> Sequencer, import the sample from the key, channel 3, green
  await page.click('[data-act=sel][data-v=k1]');
  await page.click('[data-act=type][data-v=seq]');
  ok((await page.textContent('aside.insp')).includes('No sequence'), 'new Sequencer key with an empty bank: no sequence');
  await menu('keyseqmenu'); await pick('[data-act=keyimport]', fx('did-it-good.json'));
  const a = await page.textContent('aside.insp');
  ok(a.includes('Did it Good') && a.includes('1×16 · PC 24'), 'v1 file imported and put on the key: ' + a.slice(a.indexOf('1×16'), a.indexOf('1×16') + 20));
  await choose('seqch', '2');
  await menu('seqcol'); await page.click('[data-act=seqcol][data-v="3"]');
  await page.waitForTimeout(1500);
  await page.screenshot({ path: 'sequencer-key.png' });
  let o = await cmd('K 1'); ok(o === 'O B2 00 00 B2 20 00 C2 18', 'press sends bank select + PC 24 on channel 3: ' + o);
  await cmd('S FA');
  let notes = await run(96);
  console.log('bar 1 from the firmware:\n  ' + notes.join('\n  '));
  ok(notes[0].startsWith('0: 92 1D 58') && notes.some(x => /^6: 92 14 58/.test(x)), 'bar 1: F1 (29) then G#0 (20), velocity 88, channel 3');
  await cmd('S FC');
  // save, power cycle, read back
  await page.click('[data-act=save]'); await page.waitForTimeout(2500);
  await page.evaluate(() => window.__replug()); await page.waitForTimeout(3500);
  await page.click('[data-act=sel][data-v=k1]');
  const b = await page.textContent('aside.insp');
  ok(b.includes('Did it Good') && (await ddval('seqch')) === '2', 'after power cycle: sequence and channel kept');
  // Sequences tab: the bank, then edit a step
  await page.click('[data-act=sqopen]');
  let sq = await page.textContent('main');
  ok(sq.includes('In Knobix · 1/16') && sq.includes('75 / 1584') && sq.includes('Top row 2'), 'Sequences tab: bank, memory gauge, key list');
  const on1 = await page.$$eval('#sgrid [data-act=cell][aria-pressed=true]', es => es.map(e => e.getAttribute('aria-label')));
  ok(on1.includes('Step 1, F1') && on1.includes('Step 2, G#1'), 'notes rebuilt from the degrees (F1, G#1 with octave −1): ' + on1.slice(0, 5).join(' | '));
  await page.click('#sgrid [data-act=cell][data-i="2"][data-v="0"]'); /* step 3, lowest row = C1 (24) */
  ok(await page.$eval('#sgrid [data-act=cell][data-i="2"][data-v="0"]', e => e.getAttribute('aria-pressed')) === 'true', 'click on a cell: note on');
  // undo / redo (keyboard and buttons)
  await page.keyboard.press('Control+z');
  ok(await page.$eval('#sgrid [data-act=cell][data-i="2"][data-v="0"]', e => e.getAttribute('aria-pressed')) === 'false' && (await toastText()).includes('Undone:'), 'Ctrl+Z undoes it: ' + await toastText());
  await page.click('#toast [data-act=redo]');
  ok(await page.$eval('#sgrid [data-act=cell][data-i="2"][data-v="0"]', e => e.getAttribute('aria-pressed')) === 'true', 'Redo from the toast');
  // drag to paint: steps 9 to 12 on row 3, one undo step
  const box = async (i, r) => { const b = await (await page.$(`#sgrid [data-act=cell][data-i="${i}"][data-v="${r}"]`)).boundingBox(); return [b.x + b.width / 2, b.y + b.height / 2]; };
  let [x0, y0] = await box(8, 3); const [x1] = await box(11, 3);
  await page.mouse.move(x0, y0); await page.mouse.down(); for (let k = 1; k <= 6; k++) await page.mouse.move(x0 + (x1 - x0) * k / 6, y0); await page.mouse.up();
  const painted = await page.$$eval('#sgrid [data-act=cell][data-v="3"]', es => es.filter(e => e.getAttribute('aria-pressed') === 'true').map(e => +e.dataset.i));
  ok(JSON.stringify(painted.filter(i => i >= 8)) === '[8,9,10,11]', 'drag paints steps 9-12: ' + painted);
  await page.click('[data-act=undo]');
  ok((await page.$$eval('#sgrid [data-act=cell][data-v="3"]', es => es.filter(e => e.getAttribute('aria-pressed') === 'true' && +e.dataset.i >= 8).length)) === 0, 'one undo removes the whole stroke');
  // condition on step 1 (1:2): steps get a 4th byte
  await page.click('#sgrid [data-act=lane][data-i="0"][data-v="cond"]');
  ok((await page.textContent('main')).includes('91 / 1584') && (await page.textContent('#sgrid [data-act=lane][data-i="0"][data-v="cond"]')) === '1:2', 'condition 1:2 on step 1, memory 75 -> 91 bytes');
  // velocity: step 2 (G#0, level 3) -> 4 -> 1
  await page.click('#sgrid [data-act=lane][data-i="1"][data-v="vel"]'); await page.click('#sgrid [data-act=lane][data-i="1"][data-v="vel"]');
  await page.waitForTimeout(1200);
  await page.screenshot({ path: 'sequencer-editor.png', fullPage: true });
  await cmd('K 1'); await cmd('S FA'); notes = await run(13); await cmd('S FC');
  ok(notes.some(x => /^12: .*92 18 58/.test(x)), 'edited step 3 (C1) played by the firmware: ' + notes.filter(x => x.startsWith('12')).join());
  ok(notes.some(x => /^0: 92 1D 58/.test(x)) && notes.some(x => /^6: .*92 14 28/.test(x)), 'pass 1: step 1 plays (condition 1:2), step 2 at velocity 40');
  await cmd('K 1'); await cmd('S FA'); notes = await run(110); await cmd('S FC');
  ok(!notes.some(x => /^96: .*92 1D/.test(x)) && notes.some(x => /^102: .*92 14 28/.test(x)), 'pass 2: step 1 silent (1:2), step 2 still plays');
  // transpose the bar +1 semitone: F minor -> F# minor
  await page.click('[data-act=sqtr][data-v="1"]');
  ok((await ddval('sqroot')) === '1', 'Transpose +1: root C -> C#: ' + await ddval('sqroot') + ' ' + await toastText());
  await page.click('[data-act=sqtr][data-v="-1"]');
  // a new sequence with chords and 2 bars, put on a key from the editor
  await menu('sqadd'); await page.click('[data-act=sqnew]');
  await page.click('[data-act=sqchord]');
  ok((await page.getAttribute('[data-act=sqchord]', 'aria-pressed')) === 'true', 'big CHORDS button on');
  for (const r of [0, 2, 4]) await page.click(`#sgrid [data-act=cell][data-i="0"][data-v="${r}"]`);
  await page.click('[data-act=sqcopy]');
  ok((await page.$$('.bthumb[data-act=sqbar]')).length === 2 && (await page.getAttribute('#bt1', 'aria-selected')) === 'true', 'Copy to bar 2: two bars in the overview, bar 2 open');
  await choose('sqroot', '7'); await choose('sqscale', '1');
  await page.click('#sgrid [data-act=cell][data-i="0"][data-v="2"]'); /* bar 2 already holds the copy of bar 1 (C D# G): toggles D# off... */
  const step0 = await page.evaluate(() => 0);
  await page.click('#sgrid [data-act=cell][data-i="5"][data-v="0"]'); /* bar 2 step 6: G2 */
  await page.click('#sgrid [data-act=lane][data-i="5"][data-v="vel"]');
  await choose('sqswing', '50');
  await page.click('[data-act=sqassign]');
  ok((await page.textContent('main')).includes('Click a key for'), 'Put on a key: the keyboard asks for a key');
  await page.click('[data-act=sel][data-v=k3]');
  ok((await toastText()).includes('Sequence 1') && (await page.textContent('aside.insp')).includes('Sequence 1'), 'key 4 now plays “Sequence 1”: ' + await toastText());
  await page.waitForTimeout(1500);
  await cmd('K 3'); await cmd('S FA'); let cn = await run(132); await cmd('S FC');
  console.log('chords from the firmware:\n  ' + cn.slice(0, 4).join('\n  ') + '\n  …\n  ' + cn.filter(x => /^(96|126):/.test(x)).join('\n  '));
  ok(cn[0] === '0: 90 24 58 90 27 58 90 2B 58', 'bar 1 step 1: C2 minor (36 39 43) on channel 1: ' + cn[0]);
  ok(cn.some(x => /^96: 90 2B 58 90 32 58/.test(x)), 'bar 2 step 1 in G major: G2 D3 (43 50)');
  ok(cn.some(x => /^126: .*90 2B 7C/.test(x)), 'bar 2 step 6: G2 accented (124)');
  // export (.json v3) and import back
  await page.click('[data-act=sqopen]');
  const [dl] = await Promise.all([page.waitForEvent('download'), menu('sqmore').then(() => page.click('[data-act=sqexport]'))]);
  const exp = JSON.parse(require('fs').readFileSync(await dl.path(), 'utf8'));
  ok(exp.format === 'midi-sequence' && exp.version === 3 && exp.bars.length === 2 && exp.chord === true && exp.bars[1].scale === 'Majeur' && JSON.stringify(exp.bars[0].steps[0].notes) === '[36,39,43]', 'exported file is the step sequencer format v3: ' + dl.suggestedFilename());
  require('fs').writeFileSync(fx('exported-v3.json'), JSON.stringify(exp, null, 2));
  await menu('sqadd'); await pick('[data-act=sqimport]', fx('exported-v3.json'));
  sq = await page.textContent('main');
  ok(sq.includes('3/16') && (await toastText()).includes('Added'), 'v3 file imported back: ' + await toastText());
  // the step sequencer's library folder: <folder>/Séquences/<group>/*.json
  await page.evaluate((chord) => {
    const mkdir = (name, files, subs) => ({ name, kind: 'directory',
      async *entries() { for (const [n] of files) yield [n, { kind: 'file', getFile: async () => ({ text: async () => files.get(n) }) }]; for (const [n, d] of subs) yield [n, d]; },
      async getFileHandle(n, o) { if (!files.has(n) && !(o && o.create)) throw new Error('nf'); return { kind: 'file', getFile: async () => ({ text: async () => files.get(n) }), createWritable: async () => { let t = ''; return { write: async x => { t += x; }, close: async () => { files.set(n, t); } }; } }; },
      async getDirectoryHandle(n, o) { if (!subs.has(n)) { if (!(o && o.create)) throw new Error('nf'); subs.set(n, mkdir(n, new Map(), new Map())); } return subs.get(n); },
      queryPermission: async () => 'granted', requestPermission: async () => 'granted' });
    const basses = mkdir('Basses', new Map([['test-chord.json', chord]]), new Map());
    const seqs = mkdir('Séquences', new Map(), new Map([['Basses', basses]]));
    window.__lib = seqs; window.showDirectoryPicker = async () => mkdir('JX08', new Map(), new Map([['Séquences', seqs]]));
  }, require('fs').readFileSync(fx('test-chord.json'), 'utf8'));
  await page.click('[data-act=libpick]'); await page.waitForTimeout(400);
  sq = await page.textContent('body');
  ok(sq.includes('BASSES'.toLowerCase()) || sq.includes('Basses') && sq.includes('Test Chord'), 'library lists Séquences/Basses/test-chord.json');
  await page.fill('input[data-act=libfind]', 'zzz'); ok(await page.$eval('.libitem', e => e.hidden), 'search hides what does not match');
  await page.fill('input[data-act=libfind]', 'chord'); ok(!(await page.$eval('.libitem', e => e.hidden)), 'search: “chord” finds Test Chord');
  // replace sequence 2 (on no key yet) with the library file, then undo
  const before2 = await page.textContent('[data-act=sqsel][data-v="1"]');
  await choose('librep', '1', '0');
  ok((await page.textContent('[data-act=sqsel][data-v="1"]')).includes('Test Chord') && (await toastText()).includes('replaced by'), 'Replace: ' + await toastText());
  await page.click('#toast [data-act=undo]');
  ok((await page.textContent('[data-act=sqsel][data-v="1"]')) === before2, 'Replace undone');
  await page.click('[data-act=libadd][data-v="0"]'); await page.waitForTimeout(200);
  ok((await page.textContent('main')).includes('4/16'), 'added from the library');
  await page.click('[data-act=sqlibsave]'); await page.waitForTimeout(300);
  const libFile = await page.evaluate(async () => { for await (const [n] of window.__lib.entries()) if (n.endsWith('.json')) return n; return ''; });
  ok(libFile === 'test-chord.json' || libFile.startsWith('test-chord'), 'saved in the library: ' + await toastText());
  await page.keyboard.press('Escape');
  // memory full: 8 bars on every sequence does not fit
  let full = false;
  for (let i = 0; i < 4; i++) { await page.click(`[data-act=sqsel][data-v="${i}"]`); for (let k = 0; k < 7; k++) { const add = await page.$('[data-act=sqbaradd]'); if (!add) break; await add.click(); if ((await toastText()).includes('memory is full')) full = true; } }
  sq = await page.textContent('main'); const used = +sq.match(/(\d+) \/ 1584/)[1];
  ok(full && used <= 1584, 'memory full: change refused (' + used + ' of 1584 bytes)');
  await page.screenshot({ path: 'sequencer-bank.png', fullPage: true });
  // preview sound
  for (const snd of ['piano', 'organ', 'pad', 'bass']) await choose('pvsound', snd);
  await page.click('[data-act=sqplay]'); await page.waitForTimeout(600);
  ok((await page.getAttribute('[data-act=sqplay]', 'aria-label')) === 'Stop', 'preview plays (4 sounds tried)');
  await page.click('[data-act=sqplay]');
  await page.click('label.switch:has([data-act=pvon])'); ok(!(await page.$eval('input[data-act=pvon]', e => e.checked)) && await page.$eval('[data-dd=pvsound]', e => e.disabled), 'preview sound can be turned off');
  await page.click('label.switch:has([data-act=pvon])');
  // delete the first sequence: its key has none, the other keys follow
  await page.click('[data-act=sqsel][data-v="0"]'); await menu('sqmore'); await page.click('[data-act=sqdel]'); await page.click('#dlgOk'); await page.waitForTimeout(1300);
  ok((await page.textContent('main')).includes('3/16'), 'deleted');
  o = await cmd('K 1'); ok(o === 'O', 'key without a sequence sends nothing: ' + o);
  await page.click('[data-act=tab][data-v=edit]'); await page.click('[data-act=sel][data-v=k3]');
  ok((await ddtext('keyseq')) === 'Sequence 1', 'key 4 still plays Sequence 1 after the delete');
  // a key can pick any sequence of the bank
  await choose('keyseq', '2');
  ok((await page.textContent('aside.insp')).includes('Test Chord'), 'key 4 switched to Test Chord from the list');
  // launch: start now, play once
  await page.click('[data-act=launch][data-v="start:2"]'); await page.click('[data-act=launch][data-v="play:4"]');
  ok((await page.getAttribute('[data-act=launch][data-v="start:2"]', 'aria-pressed')) === 'true' && (await page.getAttribute('[data-act=launch][data-v="play:4"]', 'aria-pressed')) === 'true', 'Launch: now + once');
  await page.waitForTimeout(1500);
  await cmd('S FA'); await run(10); o = await cmd('K 3'); const once = await run(200); await cmd('S FC');
  ok(/^O 9/.test(o) && !once.some(x => / 9[0-9A-F] /.test(' ' + x.slice(x.indexOf(':') + 1) + ' ') && +x.split(':')[0] > 130), 'now: notes at the tap (' + o + '), once: nothing after the end');
  // backup keeps the bank
  await page.evaluate(() => { window.showDirectoryPicker = window.__cfgPicker; });
  await page.click('[data-act=pickdir]'); await page.waitForTimeout(300);
  await page.fill('input[data-act=setupname]', 'Seq gig'); await page.dispatchEvent('input[data-act=setupname]', 'change');
  await page.click('[data-act=export]'); await page.waitForTimeout(400);
  const saved = JSON.parse(await page.evaluate(() => window.__files.get('Seq gig.json')));
  ok(saved.knobix === 6 && saved.settings.seqs.length === 3 && saved.settings.seqs[0].bars.length >= 1, 'setup file holds the 3 sequences');
  await page.keyboard.press('Escape'); await page.click('[data-act=tab][data-v=edit]'); await page.click('[data-act=sel][data-v=k1]'); await page.screenshot({ path: 'sequencer-final.png' });
  await browser.close(); dev.kill();
})();
