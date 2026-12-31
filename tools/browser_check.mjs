// drives the demo page (tools/export_web.sh dist, then serve dist) in headless chromium and saves screenshots.
// exits non-zero when the page does not end up running or logged an error.
// usage: node tools/browser_check.mjs <url> [out-dir] [steps]
// steps: comma separated keys (Enter, ArrowDown, Backspace...), key:holdMs, wait:ms, shot:name
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { chromium } from 'playwright';

const url = process.argv[2];
if (!url) {
    console.error('usage: node tools/browser_check.mjs <url> [out-dir] [steps]');
    process.exit(2);
}
const outDir = path.resolve(process.argv[3] || path.join(os.tmpdir(), 'flipper-shots'));
const steps = (process.argv[4] || '').split(',').filter(Boolean);
fs.mkdirSync(outDir, { recursive: true });

const browser = await chromium.launch({
    executablePath: process.env.CHROMIUM_PATH || undefined,
});
const page = await browser.newPage({ viewport: { width: 1280, height: 720 }, deviceScaleFactor: 1 });
const errors = [];
page.on('console', (msg) => {
    if (msg.type() === 'error') errors.push(msg.text());
});
page.on('pageerror', (err) => errors.push(String(err)));

let booted = true;
await page.goto(url);
await page
    .waitForFunction(() => document.getElementById('state').textContent === 'running', null, { timeout: 20000 })
    .catch(() => {
        booted = false;
    });
await page.waitForTimeout(1500);
await page.locator('#device').screenshot({ path: path.join(outDir, '00-boot.png') });

let n = 1;
for (const step of steps) {
    const [what, arg] = step.split(':');
    if (what === 'wait') {
        await page.waitForTimeout(Number(arg || 1000));
    } else if (what === 'shot') {
        const name = `${String(n++).padStart(2, '0')}-${arg}.png`;
        await page.locator('#device').screenshot({ path: path.join(outDir, name) });
    } else {
        await page.keyboard.down(what);
        await page.waitForTimeout(Number(arg || 90));
        await page.keyboard.up(what);
        await page.waitForTimeout(250);
    }
}

const state = await page.evaluate(() => document.getElementById('state').textContent);
console.log(JSON.stringify({ state, errors, shots: outDir }, null, 2));
await browser.close();
process.exit(booted && state === 'running' && errors.length === 0 ? 0 : 1);
