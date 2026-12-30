// A setup saved by the v1.4.1 configurator loads in this one with nothing lost: fixtures/setup-v1.4.1.json was exported by v1.4.1.
const { chromium } = require('playwright');
const fs = require('fs'), path = require('path');
(async () => {
  let bad = 0; const ok = (c, t) => { console.log((c ? 'OK   ' : 'FAIL ') + t); if (!c) bad = 1; };
  const file = path.join(__dirname, 'fixtures/setup-v1.4.1.json'), old = JSON.parse(fs.readFileSync(file)).settings;
  const browser = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome' });
  const page = await (await browser.newContext({ acceptDownloads: true })).newPage(); await page.setViewportSize({ width: 1360, height: 950 });
  page.on('pageerror', e => ok(false, 'page error: ' + e.message));
  await page.goto('file://' + path.resolve(__dirname, process.env.CONFIGURATOR || '../../configurator/knobix-configurator.html'));
  await page.click('[data-act=sim]'); await page.waitForSelector('aside');
  await page.setInputFiles('#file', file); await page.click('[data-act=dlgYes]'); await page.waitForTimeout(400);
  await page.click('[data-act=save]'); await page.waitForTimeout(1200);
  await page.click('[data-act=simunplug]'); await page.waitForTimeout(200); await page.click('[data-act=simplug]'); await page.waitForTimeout(2600);
  const [d] = await Promise.all([page.waitForEvent('download'), page.click('[data-act=export]')]);
  const now = JSON.parse(fs.readFileSync(await d.path())).settings;
  for (const k of ['pageCount', 'pageColor', 'active', 'muteOff', 'muteOn', 'push', 'channel']) ok(JSON.stringify(now[k]) === JSON.stringify(old[k]), k + ' kept: ' + JSON.stringify(now[k]));
  const diff = old.keys.map((k, i) => ['fx', 'group', 'cc', 'knobs', 'own'].every(f => JSON.stringify(k[f]) === JSON.stringify(now.keys[i][f])) ? -1 : i).filter(i => i >= 0);
  ok(old.keys.length === 64 && !diff.length, 'the 64 keys are the same after Save and a power cycle' + (diff.length ? ': not ' + diff : ''));
  ok(now.seqs.length === 0 && now.keys.every(k => !k.seq && !k.page), 'no Sequencer key or page appears');
  await browser.close(); process.exit(bad);
})();
