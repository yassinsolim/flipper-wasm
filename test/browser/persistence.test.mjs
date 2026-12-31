// what the firmware saves must still be there after a reboot or a reload,
// and must be gone after "reset saved data".
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { openVolume, record, events, screen, tap, useBrowser, waitForReboot, waitForState } from '../helpers/browser.mjs';

const browser = useBrowser();

// lowers the volume setting and leaves the settings app, which is when the
// firmware writes it to the sd card. returns the volume screen before and after.
async function changeVolume(page) {
    const factory = await openVolume(page);
    await tap(page, 'left');
    await page.waitForTimeout(300);
    const changed = await screen(page);
    assert.notEqual(changed, factory, 'left did not change the volume setting');
    await tap(page, ['back', 'back']);
    return { factory, changed };
}

test('a setting changed right before a reboot is still there afterwards', async () => {
    const { page, context, errors } = await browser.open();
    await page.waitForTimeout(800);
    const { changed } = await changeVolume(page);

    // no waiting for the periodic save: the reboot itself must not lose the file
    await page.click('#reboot-now');
    await waitForState(page, 'running');
    await page.waitForTimeout(800);
    assert.equal(await openVolume(page), changed, 'the volume setting was lost by the reboot');
    assert.deepEqual(errors, []);
    await context.close();
});

test('saved settings survive a page reload, and "reset saved data" brings the factory state back', async () => {
    const { page, context, errors } = await browser.open();
    await page.waitForTimeout(800);
    const { factory, changed } = await changeVolume(page);
    await page.evaluate(() => window.flipper().flush());

    await page.reload();
    await waitForState(page, 'running');
    await page.waitForTimeout(800);
    assert.equal(await openVolume(page), changed, 'the volume setting was lost by the reload');

    // declining the question changes nothing
    page.once('dialog', (dialog) => dialog.dismiss());
    await page.click('#reset-now');
    assert.equal(await page.evaluate(() => window.flipper().state), 'running');
    assert.equal(await screen(page), changed);

    await record(page);
    page.once('dialog', (dialog) => dialog.accept());
    await page.click('#reset-now');
    await waitForReboot(page);
    await page.waitForTimeout(800);
    assert.equal(await openVolume(page), factory, 'reset did not restore the factory volume');

    // and it stays reset: nothing of the old state was written back
    await page.reload();
    await waitForState(page, 'running');
    await page.waitForTimeout(800);
    assert.equal(await openVolume(page), factory, 'the old setting came back after the reset');
    assert.deepEqual(errors, []);
    await context.close();
});

test('flush resolves only once the data is in the browser database', async () => {
    const { page, context } = await browser.open();
    await page.waitForTimeout(800);
    await changeVolume(page);
    const saved = await page.evaluate(async () => {
        await window.flipper().flush();
        const db = await new Promise((resolve, reject) => {
            const request = indexedDB.open('flipper-wasm-ofw');
            request.onsuccess = () => resolve(request.result);
            request.onerror = () => reject(request.error);
        });
        const keys = await new Promise((resolve, reject) => {
            const request = db.transaction('files').objectStore('files').getAllKeys();
            request.onsuccess = () => resolve(request.result);
            request.onerror = () => reject(request.error);
        });
        db.close();
        return keys;
    });
    assert.ok(saved.includes('/sd/.int/.notification.settings'), `saved files: ${saved}`);
    await context.close();
});

test('a browser that blocks site data still runs the device, and the page says nothing is saved', async () => {
    browser.server.blockStorage();
    try {
        const { page, context, errors } = await browser.open({ boot: false });
        await record(page);
        await waitForState(page, 'running');
        await page.waitForSelector('#storage-note:not([hidden])');
        assert.equal(await page.evaluate(() => window.flipper().storageAvailable), false);

        // it works for as long as the page lives, the periodic save just has nowhere to go
        await changeVolume(page);
        await page.waitForTimeout(2500);
        assert.equal(await page.evaluate(() => window.flipper().state), 'running');
        assert.equal((await events(page, 'state')).filter((event) => event.state === 'crashed').length, 0);
        assert.deepEqual(errors, []);

        // a reboot must not hang on the save that cannot happen
        await page.click('#reboot-now');
        await waitForState(page, 'running');
        await context.close();
    } finally {
        browser.server.restore();
    }
});
