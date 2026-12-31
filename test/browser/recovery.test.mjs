// when something goes wrong the page must say so and offer a way back.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { events, record, tap, useBrowser, waitForReboot, waitForState } from '../helpers/browser.mjs';

const browser = useBrowser();
const state = (page) => page.evaluate(() => window.flipper().state);

for (const [what, route] of [
    ['the firmware', '/flipper.wasm'],
    ['the sd card image', '/sd.img'],
    ['the worker script', '/flipper-worker.js'],
]) {
    test(`${what} failing to download shows the error, and reboot works once the server is back`, async () => {
        browser.server.fail(route, 503);
        try {
            const { page, context } = await browser.open({ boot: false });
            await waitForState(page, 'crashed');
            assert.equal(await page.isVisible('#overlay'), true);
            assert.match(await page.textContent('#overlay-text'), /Firmware stopped: .+/);
            assert.equal(await page.evaluate(() => document.activeElement.id), 'reboot', 'the way out is not focused');
            assert.equal(await page.isDisabled('#pause'), true);

            // still down: trying again ends in the same place, not in a hang
            await page.keyboard.press('Enter');
            await waitForState(page, 'crashed');
            await page.waitForFunction(() => document.activeElement.id === 'reboot');

            browser.server.restore();
            await page.keyboard.press('Enter');
            await waitForState(page, 'running');
            assert.equal(await page.isVisible('#overlay'), false);
            assert.equal(await page.isDisabled('#pause'), false);
            await context.close();
        } finally {
            browser.server.restore();
        }
    });
}

test('rebooting from the firmware\'s own power menu restarts it', async () => {
    const { page, context, errors } = await browser.open();
    await page.waitForTimeout(800);
    await record(page);
    // settings > power > reboot > firmware os, confirm with right
    await tap(page, ['ok', 'up', 'up', 'ok', 'down', 'down', 'down', 'ok', 'down', 'ok', 'down', 'ok'], 450);
    await tap(page, 'right');
    await waitForReboot(page);
    const states = (await events(page, 'state')).map((event) => event.state);
    assert.deepEqual(states, ['booting', 'running'], 'a firmware reboot is not a crash');
    assert.equal(await page.isVisible('#overlay'), false);
    assert.deepEqual(errors, []);
    await context.close();
});

test('the reboot button works while the device is paused and leaves it running', async () => {
    const { page, context } = await browser.open();
    await page.click('#pause');
    await waitForState(page, 'paused');
    await record(page);
    await page.click('#reboot-now');
    await waitForReboot(page);
    assert.equal(await page.evaluate(() => window.flipper().state), 'running');
    assert.equal(await page.textContent('#pause'), 'Pause');
    await context.close();
});

test('pressing reboot many times quickly ends with one running device', async () => {
    const { page, context, errors } = await browser.open();
    await page.evaluate(() => {
        window.workers = 0;
        const Real = window.Worker;
        window.Worker = class extends Real {
            constructor(...args) {
                super(...args);
                window.workers += 1;
            }
            terminate() {
                window.workers -= 1;
                super.terminate();
            }
        };
    });
    for (let i = 0; i < 5; i++) await page.evaluate(() => void window.flipper().restart());
    await waitForState(page, 'running');
    // old instances may take a moment to save before they go
    await page.waitForFunction(() => window.workers === 1, null, { timeout: 5000 }).catch(() => {});
    assert.equal(await page.evaluate(() => window.workers), 1, 'firmware instances were left running in the background');
    assert.equal(await state(page), 'running');
    assert.deepEqual(errors, []);
    await context.close();
});
