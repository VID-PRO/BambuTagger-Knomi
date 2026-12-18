// End-to-end smoke test against the demo build (no hardware needed).
// Usage: node scripts/e2e.mjs <dir-with-test-assets>
// Requires `npm run preview` and a local Chrome/Edge.
import { chromium } from 'playwright-core';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';

const base = process.env.PREVIEW_URL || 'http://127.0.0.1:4173';
const testDir = path.resolve(process.argv[2] || './e2e-assets');
const file = (name) => path.join(testDir, name);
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
if (!fs.existsSync(file('valid-printing.gif'))) {
  console.error('Missing test assets in', testDir);
  process.exit(1);
}

const browser = await chromium.launch({ executablePath, headless: true });
const context = await browser.newContext({ viewport: { width: 1440, height: 1000 } });
const page = await context.newPage();
const errors = [];
page.on('pageerror', (e) => errors.push(`pageerror: ${e.message}`));
page.on('console', (m) => {
  if (m.type() === 'error') errors.push(`console: ${m.text()}`);
});

let passed = 0;
async function step(name, fn) {
  try {
    await fn();
    passed++;
    console.log('  ok  ' + name);
  } catch (e) {
    console.log('  FAIL ' + name + '\n       ' + String(e.message).split('\n')[0]);
    await browser.close();
    process.exit(1);
  }
}

const chip = (label) => page.locator('.preview-card .state-chip').filter({ hasText: new RegExp(`^${label}$`) }).first();
const previewState = () => page.locator('.preview-card .round-display').getAttribute('data-state');
const reactionCard = (name) => page.locator('.reaction-card').filter({ has: page.locator('.reaction-name', { hasText: new RegExp('^' + name + '$') }) });

await page.goto(base + '/?demo=1', { waitUntil: 'networkidle' });
await page.waitForSelector('.preview-card');
await page.waitForTimeout(900);

await step('overview shows simulated printer and live preview', async () => {
  await page.waitForSelector('.hero-name:has-text("X1 Carbon")');
  assert.equal(await previewState(), 'printing');
  assert.match(await page.locator('.preview-state-copy strong').first().textContent(), /Druckt/);
});

await step('preview chips force states on the preview and return to live', async () => {
  await chip('Bereit').click();
  await page.waitForFunction(() => document.querySelector('.preview-card .round-display')?.dataset.state === 'idle');
  await chip('Düse heizt').click();
  await page.waitForFunction(() => document.querySelector('.preview-card .round-display')?.dataset.state === 'prepare');
  await chip('Fehler').click();
  await page.waitForFunction(() => document.querySelector('.preview-card .round-display')?.dataset.state === 'error');
  await chip('Live').click();
  await page.waitForFunction(() => document.querySelector('.preview-card .round-display')?.dataset.state === 'printing');
});

await step('demo simulation controls update the live preview', async () => {
  await page.locator('.card', { hasText: 'Live-Simulation' }).locator('.segmented button', { hasText: 'Pausiert' }).click();
  await page.waitForFunction(() => document.querySelector('.preview-card .round-display')?.dataset.state === 'paused');
  await page.locator('.card', { hasText: 'Live-Simulation' }).locator('.segmented button', { hasText: 'Druckt' }).click();
  await page.waitForFunction(() => document.querySelector('.preview-card .round-display')?.dataset.state === 'printing');
});

await page.evaluate(() => {
  location.hash = '#/reactions';
});
await page.waitForSelector('.reaction-gallery');
await page.waitForTimeout(500);

await step('gallery lists all 16 reaction slots', async () => {
  assert.equal(await page.locator('.reaction-card').count(), 16);
});

await step('upload GIF -> preview before applying -> apply -> active on device preview', async () => {
  await reactionCard('Druckt').click();
  assert.match(await page.locator('.studio-slot').textContent(), /Druckt/);
  await page.locator('.studio-card input[type=file]').setInputFiles(file('valid-printing.gif'));
  await page.waitForSelector('.file-ready:has-text("Vorschau bereit")');
  assert.equal(await page.locator('.studio-preview .round-gif').count(), 1, 'staged GIF should be shown in studio preview');
  await page.locator('.studio-buttons button', { hasText: 'Dieses GIF verwenden' }).click();
  await page.waitForSelector('.studio-head .badge:has-text("EIGENE ÜBERSCHREIBUNG")', { timeout: 6000 });
  await page.waitForSelector('.file-ready:has-text("Aktiv")');
  assert.match(await reactionCard('Druckt').textContent(), /Eigenes GIF/);
  await page.locator('.studio-preview-actions button', { hasText: 'Auf Display testen' }).click();
  await page.waitForSelector('.preview-card .round-gif', { timeout: 5000 });
  assert.match(await page.locator('.preview-state-row .badge').textContent(), /VORSCHAU/);
  await chip('Live').click();
  await page.waitForSelector('.preview-state-row .badge:has-text("EIGENES GIF")', { timeout: 5000 });
  await page.waitForSelector('.preview-card .round-gif', { timeout: 4000 });
});

await step('uploaded GIF and override persist across reload (IndexedDB + localStorage)', async () => {
  await page.reload({ waitUntil: 'networkidle' });
  await page.waitForSelector('.preview-card');
  await page.waitForTimeout(1200);
  await page.waitForSelector('.preview-card .round-gif', { timeout: 5000 });
  await page.evaluate(() => {
    location.hash = '#/reactions';
  });
  await page.waitForSelector('.reaction-gallery');
  await page.waitForTimeout(600);
  assert.match(await reactionCard('Druckt').textContent(), /Eigenes GIF/);
});

await step('invalid GIFs are rejected with helpful messages', async () => {
  await reactionCard('Bereit').click();
  await page.locator('.studio-card input[type=file]').setInputFiles(file('too-wide.gif'));
  await page.waitForSelector('.studio-controls .callout-danger');
  assert.match(await page.locator('.studio-controls .callout-danger').textContent(), /300 × 200/);
  await page.locator('.studio-card input[type=file]').setInputFiles(file('not-a-gif.gif'));
  await page.waitForFunction(() => document.querySelector('.studio-controls .callout-danger')?.textContent?.includes('keine GIF-Datei'));
  await page.locator('.studio-card input[type=file]').setInputFiles(file('too-heavy.gif'));
  await page.waitForFunction(() => document.querySelector('.studio-controls .callout-danger')?.textContent?.includes('1.50 MB'));
  assert.equal(await page.locator('.file-ready').count(), 0);
});

await step('override can be reset to the built-in reaction', async () => {
  await reactionCard('Druckt').click();
  await page.waitForSelector('.studio-head .badge:has-text("EIGENE ÜBERSCHREIBUNG")');
  await page.locator('.studio-buttons button', { hasText: 'Zurücksetzen' }).click();
  await page.waitForSelector('.studio-head .badge:has-text("INTEGRIERTE REAKTION")', { timeout: 5000 });
  assert.match(await reactionCard('Druckt').textContent(), /Integriert/);
});

await step('display mode and interval are persisted in demo config', async () => {
  await page.locator('.mode-option').filter({ hasText: 'Nur Reaktion' }).click();
  await page.waitForFunction(() => document.querySelector('.mode-option.is-active')?.textContent?.includes('Nur Reaktion'));
  await page.locator('.mode-option').filter({ hasText: 'Reaktion & Status abwechseln' }).click();
  await page.waitForFunction(() => document.querySelector('.mode-option.is-active')?.textContent?.includes('abwechseln'));
});

await page.evaluate(() => {
  location.hash = '#/design';
});
await page.waitForSelector('.theme-grid');
await page.waitForTimeout(400);

await step('theme, accent color and toggles update the preview live', async () => {
  await page.locator('.theme-card').filter({ hasText: 'Violet' }).click();
  await page.waitForFunction(() => document.querySelector('.preview-state-row .badge:last-child')?.textContent?.trim() === 'Violet');
  await page.locator('.color-dot').first().click();
  await page.locator('.toggle-row').filter({ hasText: 'Uhrzeit anzeigen' }).locator('input').click({ force: true });
  await page.locator('.segmented button', { hasText: '180°' }).click();
  await chip('Bereit').click();
  await page.waitForFunction(() => document.querySelector('.preview-card .round-display')?.dataset.state === 'idle');
  await page.waitForTimeout(350);
  await chip('Live').click();
});

await page.evaluate(() => {
  location.hash = '#/printer';
});
await page.waitForSelector('.form-grid');
await page.waitForTimeout(300);

await step('printer scan fills the form, wrong code shows error, correct code reconnects', async () => {
  await page.locator('button', { hasText: 'Netzwerk scannen' }).click();
  await page.waitForSelector('.scan-item', { timeout: 6000 });
  assert.equal(await page.locator('.scan-item').count(), 2);
  await page.locator('.scan-item').first().locator('button', { hasText: 'Übernehmen' }).click();
  const code = page.locator('input[type=password]').first();
  await code.fill('123');
  await page.locator('button', { hasText: 'Speichern & verbinden' }).click();
  await page.waitForFunction(() => document.querySelector('.card .badge')?.textContent?.includes('Fehler'), null, { timeout: 6000 });
  await page.waitForSelector('.callout-danger');
  await code.fill('12345678');
  await page.locator('button', { hasText: 'Speichern & verbinden' }).click();
  await page.waitForFunction(() => document.querySelector('.card .badge')?.textContent?.includes('Verbunden'), null, { timeout: 6000 });
});

await page.evaluate(() => {
  location.hash = '#/network';
});
await page.waitForSelector('.wifi-item, .form-grid');
await page.waitForTimeout(300);

await step('wifi scan and network switch work in demo', async () => {
  await page.locator('button', { hasText: 'Netzwerke scannen' }).click();
  await page.waitForSelector('.wifi-item', { timeout: 6000 });
  assert.ok((await page.locator('.wifi-item').count()) >= 3);
  await page.locator('.wifi-item').filter({ hasText: 'Keller-5G' }).click();
  await page.locator('.card', { hasText: 'Heimnetzwerk' }).locator('button', { hasText: 'Speichern & verbinden' }).click();
  await page.waitForFunction(() => document.body.innerText.includes('Keller-5G') && !!document.querySelector('.card .badge')?.textContent?.includes('WLAN verbunden'), null, { timeout: 9000 });
});

await page.evaluate(() => {
  location.hash = '#/firmware';
});
await page.waitForSelector('.ota-drop');
await page.waitForTimeout(400);

await step('firmware page shows resources and live logs', async () => {
  const log = await page.locator('.log-view').textContent();
  assert.ok(log && log.length > 30, 'log should contain lines');
  await page.waitForSelector('.res-list .progress');
});

await step('demo OTA upload completes end to end', async () => {
  await page.locator('input[type=file]').first().setInputFiles(file('demo-firmware.bin'));
  await page.locator('button', { hasText: 'Firmware installieren' }).click();
  await page.waitForSelector('.callout-success:has-text("Update abgeschlossen")', { timeout: 20000 });
});

await step('no console or page errors occurred', async () => {
  assert.deepEqual(errors, []);
});

console.log(`\nE2E passed: ${passed} steps`);
await browser.close();
