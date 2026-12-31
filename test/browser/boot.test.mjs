// the page as a whole: it boots, keeps time, makes sound and respects the user's settings.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { events, openVolume, record, useBrowser } from '../helpers/browser.mjs';

const browser = useBrowser();

test('the page boots the firmware to the desktop without errors', async () => {
    const { page, context, errors } = await browser.open();
    await page.waitForTimeout(1000);
    const lit = await page.evaluate(() => window.flipper().lcd.pixels.reduce((sum, byte) => sum + (byte ? 1 : 0), 0));
    assert.ok(lit > 50, 'the lcd is blank');
    assert.equal(await page.textContent('#state'), 'running');
    assert.equal(await page.isVisible('#overlay'), false);
    assert.equal(await page.isVisible('#storage-note'), false);
    assert.equal(await page.evaluate(() => window.flipper().buzzer.ctx), null, 'audio was started without a user gesture');
    assert.deepEqual(errors, []);
    await context.close();
});

test('the firmware clock keeps pace with real time', async () => {
    const { page, context } = await browser.open();
    const [first, second] = await page.evaluate(
        () =>
            new Promise((resolve) => {
                const seen = [];
                window.flipper().addEventListener('stats', (event) => {
                    seen.push({ tick: event.detail.tick, wall: performance.now(), busy: event.detail.busy });
                    if (seen.length === 3) resolve(seen.slice(1));
                });
            }),
    );
    const rate = (second.tick - first.tick) / (second.wall - first.wall);
    assert.ok(rate > 0.95 && rate < 1.05, `the firmware runs at ${rate.toFixed(3)}x real time`);
    assert.ok(second.busy < 0.25, `an idle firmware keeps the worker ${(second.busy * 100).toFixed(1)}% busy`);
    await context.close();
});

test('a beep reaches the page with its exact length and plays through web audio', async () => {
    const { page, context, errors } = await browser.open();
    await page.waitForTimeout(800);
    await openVolume(page);
    await record(page);

    // a real key press: browsers only start audio from one
    await page.keyboard.press('ArrowLeft', { delay: 90 });
    await page.waitForTimeout(600);
    const beep = await events(page, 'speaker');
    assert.equal(beep.length, 2, `a start and a stop, got ${JSON.stringify(beep)}`);
    const [start, stop] = beep;
    assert.ok(Math.abs(start.frequency - 523.25) < 0.01, `frequency ${start.frequency}`);
    assert.ok(start.volume > 0);
    assert.equal(stop.volume, 0);
    const length = stop.time - start.time;
    assert.ok(length >= 99.5 && length <= 101.5, `the 100 ms beep is reported as ${length.toFixed(2)} ms`);
    // the time is on the page's wall clock, close to now
    const age = (await page.evaluate(() => performance.timeOrigin + performance.now())) - start.time;
    assert.ok(age > 0 && age < 5000, `the beep is dated ${age.toFixed(0)} ms ago`);

    assert.equal(await page.evaluate(() => window.flipper().buzzer.unlocked), true, 'audio did not start on the key press');
    assert.deepEqual(errors, []);
    await context.close();
});

test('mute is a toggle that is remembered across reloads', async () => {
    const { page, context } = await browser.open();
    assert.equal(await page.getAttribute('#mute', 'aria-pressed'), 'false');
    await page.click('#mute');
    assert.equal(await page.getAttribute('#mute', 'aria-pressed'), 'true');
    assert.equal(await page.evaluate(() => window.flipper().muted), true);

    await page.reload();
    await page.waitForFunction(() => window.flipper);
    assert.equal(await page.getAttribute('#mute', 'aria-pressed'), 'true');
    assert.equal(await page.evaluate(() => window.flipper().muted), true);

    // muted audio is silent at the output, whatever the firmware plays
    await page.keyboard.press('ArrowDown');
    assert.equal(await page.evaluate(() => window.flipper().buzzer.master.gain.value), 0);
    await page.click('#mute');
    assert.equal(await page.getAttribute('#mute', 'aria-pressed'), 'false');
    await page.waitForFunction(() => window.flipper().buzzer.master.gain.value === 1);
    await context.close();
});

test('with "reduce motion" set the vibration does not shake the device', async () => {
    for (const [reducedMotion, expected] of [['no-preference', true], ['reduce', false]]) {
        const { page, context } = await browser.open({ reducedMotion, boot: false });
        await page.evaluate(() => window.flipper().dispatchEvent(new CustomEvent('vibro', { detail: { on: true } })));
        const moves = await page.evaluate(() => document.querySelector('.shell').getAnimations().length > 0);
        assert.equal(moves, expected, `prefers-reduced-motion: ${reducedMotion}`);
        await context.close();
    }
});

test('the screen and the buttons have names for assistive technology', async () => {
    const { page, context } = await browser.open({ boot: false });
    for (const name of ['Up', 'Down', 'Left', 'Right', 'OK', 'Back']) {
        assert.equal(await page.getByRole('button', { name, exact: true }).count(), 1, `no button named ${name}`);
    }
    assert.equal(await page.getByRole('img', { name: 'Flipper Zero screen' }).count(), 1);
    assert.equal(await page.getByRole('group', { name: 'Flipper Zero emulator' }).count(), 1);
    assert.equal(await page.getByRole('status').filter({ hasText: /booting|running|loading/ }).count(), 1);
    await context.close();
});
