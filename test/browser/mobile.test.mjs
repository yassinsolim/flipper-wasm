// the page on a phone: layout, touch, and a sharp lcd on dense screens.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { events, record, screen, useBrowser } from '../helpers/browser.mjs';

const browser = useBrowser();
const PHONE = { viewport: { width: 390, height: 844 }, deviceScaleFactor: 3, hasTouch: true, isMobile: true };

for (const width of [390, 360]) {
    test(`on a ${width} px wide phone everything fits the width and the buttons are finger sized`, async () => {
        const { page, context } = await browser.open({ ...PHONE, viewport: { width, height: 780 } });
        const layout = await page.evaluate(() => ({
            pageWidth: document.documentElement.scrollWidth,
            viewport: window.innerWidth,
            buttons: [...document.querySelectorAll('[data-button], .actions button:not([hidden])')].map((el) => {
                const box = el.getBoundingClientRect();
                return { name: el.dataset.button || el.id, left: box.left, right: box.right, width: box.width, height: box.height };
            }),
            lcd: document.querySelector('#lcd-slot canvas').getBoundingClientRect().toJSON(),
        }));
        assert.ok(layout.pageWidth <= layout.viewport, `the page is ${layout.pageWidth} px wide on a ${layout.viewport} px screen`);
        assert.ok(layout.lcd.left >= 0 && layout.lcd.right <= layout.viewport, 'the lcd is cut off');
        assert.ok(layout.lcd.width >= 256, `the lcd is only ${layout.lcd.width} px wide`);
        for (const button of layout.buttons) {
            assert.ok(button.left >= 0 && button.right <= layout.viewport, `${button.name} is off screen`);
            if (button.name in { up: 1, down: 1, left: 1, right: 1, ok: 1, back: 1 }) {
                assert.ok(button.width >= 44 && button.height >= 44, `${button.name} is ${button.width}x${button.height} px`);
            }
        }
        await context.close();
    });
}

for (const [name, options] of [
    ['a phone at 3x', PHONE],
    ['a laptop at 1.25x', { viewport: { width: 1280, height: 720 }, deviceScaleFactor: 1.25 }],
    ['a tablet at 2x', { viewport: { width: 820, height: 1180 }, deviceScaleFactor: 2 }],
    ['a desktop at 1x', { viewport: { width: 1920, height: 1080 }, deviceScaleFactor: 1 }],
]) {
    test(`on ${name} every lcd pixel covers a whole number of screen pixels`, async () => {
        const { page, context } = await browser.open({ ...options, boot: false });
        const lcd = await page.evaluate(() => {
            const canvas = document.querySelector('#lcd-slot canvas');
            const box = canvas.getBoundingClientRect();
            return { image: canvas.width, imageHeight: canvas.height, screen: box.width * devicePixelRatio, height: box.height * devicePixelRatio };
        });
        assert.equal(lcd.image % 128, 0);
        assert.ok(lcd.image >= 256, `the lcd image is only ${lcd.image} px wide`);
        assert.ok(Math.abs(lcd.screen - lcd.image) < 0.01, `a ${lcd.image} px image is stretched over ${lcd.screen} screen pixels`);
        assert.ok(Math.abs(lcd.height - lcd.imageHeight) < 0.01);
        await context.close();
    });
}

test('the lcd keeps whole pixels when the window is resized', async () => {
    const { page, context } = await browser.open({ viewport: { width: 1280, height: 720 }, boot: false });
    const width = () => page.evaluate(() => document.querySelector('#lcd-slot canvas').width);
    assert.equal(await width(), 512);
    await page.setViewportSize({ width: 800, height: 700 });
    await page.waitForFunction(() => document.querySelector('#lcd-slot canvas').width === 384);
    await page.setViewportSize({ width: 360, height: 700 });
    await page.waitForFunction(() => document.querySelector('#lcd-slot canvas').width === 256);
    // the picture is redrawn at the new size, not left blank
    const drawn = await page
        .waitForFunction(
            () => {
                const canvas = document.querySelector('#lcd-slot canvas');
                const data = canvas.getContext('2d').getImageData(0, 0, canvas.width, canvas.height).data;
                const colors = new Set();
                for (let i = 0; i < data.length; i += 4) colors.add((data[i] << 16) | (data[i + 1] << 8) | data[i + 2]);
                return colors.size >= 2;
            },
            null,
            { timeout: 10000 },
        )
        .then(() => true, () => false);
    assert.ok(drawn, 'the resized lcd is blank');
    await context.close();
});

// a finger put down on an element and dragged up the screen, as real touch events
async function dragUp(context, page, selector, distance = 300) {
    const box = await page.locator(selector).boundingBox();
    const x = Math.round(box.x + box.width / 2);
    let y = Math.round(box.y + box.height / 2);
    const cdp = await context.newCDPSession(page);
    await cdp.send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] });
    for (let moved = 0; moved < distance; moved += 20) {
        y -= 20;
        await cdp.send('Input.dispatchTouchEvent', { type: 'touchMove', touchPoints: [{ x, y }] });
        await page.waitForTimeout(16);
    }
    await cdp.send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    await page.waitForTimeout(400);
    await cdp.detach();
}

const presses = async (page) => (await events(page, 'button')).map((event) => event.button + (event.pressed ? '+' : '-'));

test('a tap on an on-screen button presses it', async () => {
    const { page, context, errors } = await browser.open(PHONE);
    await page.waitForTimeout(800);
    await record(page);
    const desktop = await screen(page);
    await page.tap('[data-button="ok"]');
    await page.waitForTimeout(600);
    assert.deepEqual(await presses(page), ['ok+', 'ok-']);
    assert.notEqual(await screen(page), desktop, 'the tap did not open the main menu');
    assert.deepEqual(errors, []);
    await context.close();
});

test('a finger dragged over the screen of the device scrolls the page', async () => {
    const { page, context } = await browser.open(PHONE);
    await record(page);
    await dragUp(context, page, '#lcd-slot');
    assert.ok(await page.evaluate(() => window.scrollY) > 100, 'the device swallowed the scroll gesture');
    assert.deepEqual(await presses(page), []);
    await context.close();
});

test('a finger that slides off a button holds it without scrolling, and lifting it releases the button', async () => {
    const { page, context } = await browser.open(PHONE);
    await page.waitForTimeout(800);
    await record(page);
    await dragUp(context, page, '[data-button="down"]');
    assert.equal(await page.evaluate(() => window.scrollY), 0, 'holding a button scrolled the page');
    assert.deepEqual(await presses(page), ['down+', 'down-'], 'the button was not pressed once and released');
    await context.close();
});
