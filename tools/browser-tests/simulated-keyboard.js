const { chromium } = require('playwright');
(async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome' });
  const page = await browser.newPage({ viewport: { width: 1360, height: 950 } });
  page.on('pageerror', e => console.log('PAGEERR', e.message));
  await page.goto('file://' + require('path').resolve(__dirname, process.env.CONFIGURATOR || '../../configurator/knobix-configurator.html'));
  await page.click('[data-act=sim]'); await page.waitForSelector('aside');
  console.log('status:', await page.textContent('#status'));
  await page.click('[data-act=rename]'); await page.fill('#nameIn', 'Stage A'); await page.click('[data-act=nameOk]');
  await page.click('[data-act=save]'); await page.waitForTimeout(800);
  await page.click('[data-act=simunplug]'); await page.waitForTimeout(200);
  console.log('unplugged:', await page.textContent('#status'));
  await page.click('[data-act=simplug]'); await page.waitForTimeout(2600);
  console.log('replugged:', await page.textContent('#status'));
  // FX key params + group label
  await page.click('[data-v=k1]');
  console.log('fx labels:', await page.$$eval('aside .row > span:first-child', e => e.map(x => x.textContent)));
  await page.click('[data-act=view][data-v=active]');
  console.log('key colors:', await page.$$eval('.key', e => e.slice(0, 4).map(x => x.style.background)));
  await page.screenshot({ path: 'active.png' });
  // push group on knob 0 -> dialog replace
  await page.click('[data-v=n0]'); await page.click('[data-act=pop][data-v=dd-push]'); await page.click('[data-act=ddpick][data-v="push||group"]');
  console.log('dialog:', await page.textContent('#dlgT'));
  await page.click('[data-act=dlgYes]');
  await page.click('[data-v=n2]'); console.log('big knob push now:', await page.getAttribute('[data-dd=push]', 'data-value'));
  await page.click('[data-act=pickdir]'); await page.waitForTimeout(200);
  console.log('files:', await page.$$eval('[data-act=loadfile]', e => e.map(x => x.dataset.v)));
  await page.keyboard.press('Escape'); await page.click('[data-act=simsecond]'); await page.click('[data-act=pop][data-v=dev]'); await page.click('[data-act=disconnect]'); await page.click('[data-act=connect]'); await page.waitForTimeout(1500);
  console.log('picker:', await page.$$eval('[data-act=pick]', e => e.map(x => x.textContent)));
  await browser.close();
})();
