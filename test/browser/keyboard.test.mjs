// which keys and clicks reach the device, and which stay with the page.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { events, record, screen, useBrowser, waitForState } from '../helpers/browser.mjs';

const browser = useBrowser();

// button presses the device saw, as "ok+" (down) and "ok-" (up)
async function presses(page) {
    await page.waitForTimeout(250);
    return (await events(page, 'button')).map((event) => event.button + (event.pressed ? '+' : '-'));
}

test('enter and space are the ok button, arrows the d-pad, backspace and escape back', async () => {
    const { page, context, errors } = await browser.open();
    await record(page);
    const desktop = await screen(page);

    await page.keyboard.press('Enter', { delay: 90 });
    assert.deepEqual(await presses(page), ['ok+', 'ok-']);
    await page.waitForTimeout(400);
    assert.notEqual(await screen(page), desktop, 'enter did not open the main menu');

    for (const key of ['ArrowDown', 'ArrowUp', 'ArrowLeft', 'ArrowRight', 'Escape', 'Backspace', ' ']) {
        await page.keyboard.press(key, { delay: 90 });
    }
    assert.deepEqual((await presses(page)).slice(2), [
        'down+', 'down-', 'up+', 'up-', 'left+', 'left-', 'right+', 'right-', 'back+', 'back-', 'back+', 'back-', 'ok+', 'ok-',
    ]);
    assert.deepEqual(errors, []);
    await context.close();
});

test('ok stays down until both enter and space are up', async () => {
    const { page, context } = await browser.open();
    await record(page);
    await page.keyboard.down('Enter');
    await page.keyboard.down(' ');
    await page.keyboard.up('Enter');
    assert.deepEqual(await presses(page), ['ok+']);
    await page.keyboard.up(' ');
    assert.deepEqual(await presses(page), ['ok+', 'ok-']);
    await context.close();
});

test('enter on the focused pause button pauses, and does not press ok on the device', async () => {
    const { page, context } = await browser.open();
    await record(page);
    await page.focus('#pause');
    await page.keyboard.press('Enter');
    await waitForState(page, 'paused');
    await page.keyboard.press(' ');
    await waitForState(page, 'running');
    assert.deepEqual(await presses(page), []);
    await context.close();
});

test('browser shortcuts are left alone: alt+left, ctrl+arrows, meta+enter', async () => {
    const { page, context } = await browser.open();
    await record(page);
    await page.evaluate(() => {
        window.swallowed = [];
        window.addEventListener('keydown', (event) => {
            if (event.defaultPrevented) window.swallowed.push(event.key);
        });
    });
    for (const combo of ['Alt+ArrowLeft', 'Alt+ArrowRight', 'Control+ArrowDown', 'Meta+Enter', 'Control+Backspace']) {
        await page.keyboard.press(combo);
    }
    assert.deepEqual(await page.evaluate(() => window.swallowed), [], 'the page cancelled a browser shortcut');
    assert.deepEqual(await presses(page), []);
    assert.equal(await page.evaluate(() => window.flipper().state), 'running');
    await context.close();
});

test('typing in a form field of the host page does not press device buttons', async () => {
    const { page, context } = await browser.open();
    await record(page);
    await page.evaluate(() => {
        const field = document.createElement('input');
        field.id = 'field';
        document.querySelector('.panel').append(field);
        field.focus();
    });
    await page.keyboard.type('a b c');
    await page.keyboard.press('Backspace');
    await page.keyboard.press('ArrowLeft');
    await page.keyboard.type('x');
    // "a b c", minus the c, then an x in front of the last space
    assert.equal(await page.inputValue('#field'), 'a bx ', 'the field did not get the keys');
    assert.deepEqual(await presses(page), []);
    await context.close();
});

test('with an on-screen button focused, arrows still drive the d-pad and enter presses that button', async () => {
    const { page, context } = await browser.open();
    await record(page);
    await page.focus('[data-button="up"]');
    await page.keyboard.press('ArrowDown', { delay: 90 });
    assert.deepEqual(await presses(page), ['down+', 'down-']);
    await page.keyboard.press('Enter', { delay: 90 });
    await page.keyboard.press(' ', { delay: 90 });
    assert.deepEqual((await presses(page)).slice(2), ['up+', 'up-', 'up+', 'up-']);

    // tabbing away while the key is down must not leave the button stuck
    await page.keyboard.down('Enter');
    await page.keyboard.press('Tab');
    await page.keyboard.up('Enter');
    assert.deepEqual((await presses(page)).slice(6), ['up+', 'up-']);
    await context.close();
});

test('clicking a button with the mouse does not move keyboard focus onto it', async () => {
    const { page, context } = await browser.open();
    await record(page);
    await page.click('[data-button="down"]', { delay: 90 });
    await page.click('#pause');
    await waitForState(page, 'paused');
    await page.click('#pause');
    await waitForState(page, 'running');
    assert.equal(await page.evaluate(() => document.activeElement.tagName), 'BODY');

    // so enter is still the device's ok, not a second click on the last button
    await page.keyboard.press('Enter', { delay: 90 });
    assert.deepEqual(await presses(page), ['down+', 'down-', 'ok+', 'ok-']);
    assert.equal(await page.evaluate(() => window.flipper().state), 'running');
    await context.close();
});

test('a key held when the window loses focus is released', async () => {
    const { page, context } = await browser.open();
    await record(page);
    await page.keyboard.down('ArrowDown');
    await page.evaluate(() => window.dispatchEvent(new Event('blur')));
    assert.deepEqual(await presses(page), ['down+', 'down-']);
    // the late keyup belongs to nobody and must not be swallowed or sent twice
    await page.keyboard.up('ArrowDown');
    assert.deepEqual(await presses(page), ['down+', 'down-']);
    await context.close();
});
