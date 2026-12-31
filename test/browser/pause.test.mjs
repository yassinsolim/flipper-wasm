// pausing: by the user, and by the page while the device cannot be seen.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { events, record, screen, setTabVisible, tap, useBrowser, waitForState } from '../helpers/browser.mjs';

const browser = useBrowser();
const state = (page) => page.evaluate(() => window.flipper().state);

test('a pause the user asked for survives the tab being hidden and shown again', async () => {
    const { page, context } = await browser.open();
    await page.click('#pause');
    await waitForState(page, 'paused');
    assert.equal(await page.textContent('#pause'), 'Resume');

    await setTabVisible(page, false);
    await setTabVisible(page, true);
    await page.waitForTimeout(200);
    assert.equal(await state(page), 'paused', 'coming back to the tab resumed a device the user had paused');

    await page.click('#pause');
    await waitForState(page, 'running');
    assert.equal(await page.textContent('#pause'), 'Pause');
    await context.close();
});

test('a hidden tab pauses the device and showing it again resumes it', async () => {
    const { page, context } = await browser.open();
    await setTabVisible(page, false);
    assert.equal(await state(page), 'paused');
    assert.equal(await page.textContent('#state'), 'paused (not visible)');
    assert.equal(await page.textContent('#pause'), 'Pause', 'the button must only speak for the user');

    // the firmware really stands still: it reports its clock every two seconds while it runs
    await record(page, ['stats']);
    await page.waitForTimeout(2600);
    assert.deepEqual(await events(page, 'stats'), [], 'a paused firmware kept running');

    await setTabVisible(page, true);
    assert.equal(await state(page), 'running');
    await page.waitForFunction(() => window.recorded.length > 0, null, { timeout: 5000 });
    await context.close();
});

test('a page that loads in a hidden tab boots the device paused, and runs it once shown', async () => {
    const context = await browser.browser.newContext();
    await context.addInitScript(() => {
        let shown = false;
        Object.defineProperty(document, 'visibilityState', { configurable: true, get: () => (shown ? 'visible' : 'hidden') });
        window.showTab = () => {
            shown = true;
            document.dispatchEvent(new Event('visibilitychange'));
        };
    });
    const { page } = await browser.open({ context, boot: false });
    await waitForState(page, 'paused');
    await page.evaluate(() => window.showTab());
    await waitForState(page, 'running');
    await context.close();
});

test('button presses made while paused are not delivered when the device continues', async () => {
    const { page, context } = await browser.open();
    // the settings list: a screen that only changes when a button is pressed
    await tap(page, ['ok', 'up', 'up', 'ok']);
    await page.waitForTimeout(500);
    await record(page);
    await page.click('#pause');
    await waitForState(page, 'paused');
    const frozen = await screen(page);

    await page.keyboard.press('ArrowDown', { delay: 90 });
    await page.click('[data-button="down"]', { delay: 90 });
    await page.waitForTimeout(200);
    assert.deepEqual(await events(page, 'button'), []);

    await page.click('#pause');
    await waitForState(page, 'running');
    await page.waitForTimeout(700);
    assert.equal(await screen(page), frozen, 'the firmware saw a press that was made during the pause');

    // and it is not stuck: the same key works now
    await page.keyboard.press('ArrowDown', { delay: 90 });
    await page.waitForTimeout(500);
    assert.notEqual(await screen(page), frozen);
    await context.close();
});

test('a button held down when the device pauses is released', async () => {
    const { page, context } = await browser.open();
    await record(page);
    await page.keyboard.down('ArrowDown');
    await page.evaluate(() => window.flipper().pause());
    await page.waitForTimeout(250);
    assert.deepEqual(
        (await events(page, 'button')).map((event) => event.pressed),
        [true, false],
    );
    await page.keyboard.up('ArrowDown');
    await context.close();
});
