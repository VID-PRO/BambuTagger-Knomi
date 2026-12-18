// Generates LVGL C fonts from assets/fonts/Poppins-SemiBold.ttf.
// Usage: node scripts/gen_fonts.mjs   (requires network for `npx lv_font_conv` on first run)
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const FONT = path.join(ROOT, 'assets', 'fonts', 'Poppins-SemiBold.ttf');
const OUT_DIR = path.join(ROOT, 'src', 'fonts');
const SIZES = [10, 12, 14, 16, 18, 28, 44];
const SYMBOLS = '…–—‘’“”•';

if (!fs.existsSync(FONT)) {
  console.error('Missing font:', FONT);
  process.exit(1);
}
fs.mkdirSync(OUT_DIR, { recursive: true });

for (const size of SIZES) {
  const out = path.join(OUT_DIR, `poppins_${size}.c`);
  const args = [
    '-y',
    'lv_font_conv@1.5.3',
    '--font', FONT,
    '--size', String(size),
    '--bpp', '4',
    '--format', 'lvgl',
    '--lv-include', 'lvgl.h',
    '--lv-font-name', `poppins_${size}`,
    '--range', '0x20-0x7E',
    '--range', '0xB0',
    '--range', '0xB7',
    '--range', '0xC0-0xFF',
    '--symbols', SYMBOLS,
    '-o', out,
  ];
  console.log(`poppins_${size} ...`);
  execFileSync('npx', args, { stdio: ['ignore', 'ignore', 'inherit'], cwd: ROOT, shell: process.platform === 'win32' });
  console.log(`  -> ${path.relative(ROOT, out)} (${(fs.statSync(out).size / 1024).toFixed(1)} KB)`);
}
console.log('Fonts generated.');
