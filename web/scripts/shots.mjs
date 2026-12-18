// Visual QA / documentation screenshots for the demo build.
// Usage: node scripts/shots.mjs <outDir> [baseUrl]
// Requires the preview server (`npm run preview`) and a local Chrome/Edge.
import { chromium } from 'playwright-core';
import fs from 'node:fs';
import path from 'node:path';

const outDir = path.resolve(process.argv[2] || '../docs/screenshots');
const base = process.argv[3] || 'http://127.0.0.1:4173';
const chromeCandidates = [
  process.env.CHROME_PATH,
  'C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
  '/usr/bin/google-chrome',
  '/usr/bin/chromium',
  '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
].filter(Boolean);
const executablePath = chromeCandidates.find((p) => fs.existsSync(p));
if (!executablePath) {
  console.error('No Chrome/Edge found. Set CHROME_PATH.');
  process.exit(1);
}

fs.mkdirSync(outDir, { recursive: true });

const browser = await chromium.launch({ executablePath, headless: true });
const context = await browser.newContext({ viewport: { width: 1440, height: 1000 }, deviceScaleFactor: 1 });
const page = await context.newPage();
let errors = 0;
page.on('console', (m) => {
  if (m.type() === 'error') {
    errors++;
    console.log('CONSOLE ERROR:', m.text());
  }
});
page.on('pageerror', (e) => {
  errors++;
  console.log('PAGE ERROR:', e.message);
});

const url = `${base}/?demo=1`;
await page.goto(url, { waitUntil: 'networkidle' });
await page.waitForSelector('.preview-card');
await page.waitForTimeout(1400);

const routes = [
  ['overview', '#/', 'overview'],
  ['reactions', '#/reactions', 'reactions'],
  ['design', '#/design', 'design'],
  ['printer', '#/printer', 'printer'],
  ['network', '#/network', 'network'],
  ['firmware', '#/firmware', 'firmware'],
];

for (const [, hash, file] of routes) {
  await page.evaluate((h) => {
    location.hash = h;
  }, hash);
  await page.waitForTimeout(1100);
  await page.screenshot({ path: path.join(outDir, `${file}.png`) });
  console.log('shot', file);
}

// Reaction studio (large preview + GIF selection panel)
await page.evaluate(() => {
  location.hash = '#/reactions';
});
await page.waitForSelector('.reaction-gallery');
await page.waitForTimeout(500);
await page.locator('.reaction-card').filter({ hasText: 'Druckt' }).first().click();
await page.waitForTimeout(700);
await page.locator('.studio-card').scrollIntoViewIfNeeded();
await page.waitForTimeout(500);
await page.locator('.studio-card').screenshot({ path: path.join(outDir, 'reaction-studio.png') });
console.log('shot reaction-studio');

// Preview state gallery: capture the round display for every forced state.
const statesDir = path.join(outDir, 'states');
fs.rmSync(statesDir, { recursive: true, force: true });
fs.mkdirSync(statesDir, { recursive: true });
await page.evaluate(() => {
  location.hash = '#/';
});
await page.waitForTimeout(900);
const chips = await page.locator('.preview-card .state-chip').allTextContents();
const manifest = [];
let idx = 0;
for (const label of chips) {
  await page.locator('.preview-card .state-chip', { hasText: new RegExp(`^${label}$`) }).first().click();
  const expect = label === 'Live' ? null : label;
  await page.waitForTimeout(expect ? 900 : 700);
  const file = `state-${String(idx).padStart(2, '0')}.png`;
  await page.locator('.preview-card .preview-stage').screenshot({ path: path.join(statesDir, file) });
  manifest.push({ label: label === 'Live' ? 'Live (Druckt)' : label, file });
  console.log('state', label);
  idx++;
}
await page.locator('.preview-card .state-chip', { hasText: /^Live$/ }).first().click();
fs.writeFileSync(path.join(statesDir, 'manifest.json'), JSON.stringify(manifest, null, 2));

console.log(errors === 0 ? 'DONE (no console errors)' : `DONE with ${errors} console errors`);
await browser.close();
process.exit(errors === 0 ? 0 : 2);
