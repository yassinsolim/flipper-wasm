// opens the demo page in headless chromium for the browser tests.
import { after, before } from 'node:test';
import { chromium } from 'playwright';
import { requireBuild } from './runtime.mjs';
import { startServer } from './server.mjs';

// desktop > main menu > settings > lcd and notifications > volume
export const TO_VOLUME = ['ok', 'up', 'up', 'ok', 'down', 'ok', 'down', 'down', 'down', 'down'];
// what the firmware needs to finish a screen change before the next key
const SETTLE_MS = 350;

// one browser and one server for a test file; every test opens its own page
// in a fresh context, so no saved data leaks from one test into the next
export function useBrowser() {
    const shared = { browser: null, server: null, contexts: [] };

    before(async () => {
        requireBuild();
        shared.server = await startServer();
        shared.browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH || undefined });
    });

    after(async () => {
        if (shared.browser) await shared.browser.close();
        if (shared.server) await shared.server.close();
    });

    // boot: wait until the firmware runs. errors: uncaught page errors and console errors so far.
    shared.open = async ({ boot = true, context = null, ...contextOptions } = {}) => {
        const owned = context || (await shared.browser.newContext({ viewport: { width: 1280, height: 720 }, ...contextOptions }));
        const page = await owned.newPage();
        const errors = [];
        page.on('pageerror', (err) => errors.push(String(err)));
        page.on('console', (msg) => {
            if (msg.type() === 'error') errors.push(msg.text());
        });
        await page.goto(shared.server.url);
        if (boot) await waitForState(page, 'running');
        return { page, context: owned, errors };
    };

    return shared;
}

export function waitForState(page, state, timeout = 20000) {
    return page.waitForFunction((wanted) => window.flipper && window.flipper().state === wanted, state, { timeout });
}

// records what the device reports from now on, readable with events()
export async function record(page, types = ['button', 'state', 'speaker', 'storage']) {
    await page.evaluate((names) => {
        window.recorded = [];
        for (const name of names) {
            window.flipper().addEventListener(name, (event) => window.recorded.push({ type: name, ...event.detail }));
        }
    }, types);
}

export function events(page, type) {
    return page.evaluate((name) => window.recorded.filter((event) => !name || event.type === name), type);
}

// resolves once the device has gone through a reboot since record() was called.
// a reboot can be over in a few hundred milliseconds, too quick to catch by polling the state.
export function waitForReboot(page, timeout = 20000) {
    return page.waitForFunction(
        () => {
            const states = window.recorded.filter((event) => event.type === 'state').map((event) => event.state);
            const booting = states.indexOf('booting');
            return booting >= 0 && states.indexOf('running', booting) > booting;
        },
        null,
        { timeout },
    );
}

// the lcd as the firmware last drew it, as a string that compares with ===
export function screen(page) {
    return page.evaluate(() => Array.from(window.flipper().lcd.pixels, (byte) => byte.toString(16).padStart(2, '0')).join(''));
}

// presses device buttons one after the other, the way the page's own controls do
export async function tap(page, buttons, settleMs = SETTLE_MS) {
    for (const button of [].concat(buttons)) {
        await page.evaluate((name) => window.flipper().tap(name, 90), button);
        await page.waitForTimeout(settleMs);
    }
}

// from the desktop to the volume setting; returns what the screen shows there
export async function openVolume(page) {
    await tap(page, TO_VOLUME);
    await page.waitForTimeout(300);
    return screen(page);
}

// makes the page believe its tab was hidden or shown again
export async function setTabVisible(page, visible) {
    await page.evaluate((shown) => {
        Object.defineProperty(document, 'visibilityState', { configurable: true, get: () => (shown ? 'visible' : 'hidden') });
        Object.defineProperty(document, 'hidden', { configurable: true, get: () => !shown });
        document.dispatchEvent(new Event('visibilitychange'));
    }, visible);
}
