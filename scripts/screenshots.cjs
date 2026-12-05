#!/usr/bin/env node
// Capture the console screenshots in docs/img/ from a running console
// (simulator, replay or the real car through the bridge).
//
//   node scripts/screenshots.cjs [--url http://localhost:8080] [--out docs/img] [--wait 3]
//
// Needs Playwright with Chromium. Look at every image before committing it:
// the top bar shows where the data came from (Simulated / Replay / hardware).
const { chromium } = require('playwright');
const path = require('node:path');

const args = Object.fromEntries(
  process.argv.slice(2).reduce((acc, a, i, arr) => (a.startsWith('--') ? [...acc, [a.slice(2), arr[i + 1]]] : acc), []),
);
const url = args.url || 'http://localhost:8080';
const out = args.out || path.join(__dirname, '..', 'docs', 'img');
const wait = Number(args.wait || 3) * 1000;

(async () => {
  const browser = await chromium.launch();
  const shot = async (name, { theme = 'dark', view = 'Live', width = 1600, height = 1000, full = false, phone = false } = {}) => {
    const ctx = await browser.newContext(
      phone ? { viewport: { width: 390, height: 844 }, deviceScaleFactor: 3, isMobile: true, colorScheme: theme }
            : { viewport: { width, height }, deviceScaleFactor: 2, colorScheme: theme },
    );
    const page = await ctx.newPage();
    const errors = [];
    page.on('console', (m) => m.type() === 'error' && errors.push(m.text()));
    await page.goto(url);
    await page.waitForTimeout(wait);
    if (view !== 'Live') {
      await page.getByText(view, { exact: true }).first().click();
      await page.waitForTimeout(1000);
    }
    const file = path.join(out, name);
    await page.screenshot({ path: file, fullPage: full });
    console.log(`${file}${errors.length ? `  console errors: ${errors.join(' | ')}` : ''}`);
    await ctx.close();
  };
  await shot('console-live-dark.png');
  await shot('console-live-light.png', { theme: 'light' });
  await shot('console-live-details.png', { full: true });
  await shot('console-live-phone.png', { phone: true });
  await shot('console-diagnostics.png', { view: 'Diagnostics', full: true });
  await shot('console-events.png', { view: 'Events' });
  await browser.close();
})().catch((e) => {
  console.error(e);
  process.exit(1);
});
