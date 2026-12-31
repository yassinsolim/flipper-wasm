// the firmware itself, driven straight from node: boot, clock, speaker log, leaks.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { bootFlipper } from '../helpers/runtime.mjs';

// desktop > main menu > settings > lcd and notifications > volume
const TO_VOLUME = ['ok', 'up', 'up', 'ok', 'down', 'ok', 'down', 'down', 'down', 'down'];

function litPixels(pixels) {
    let lit = 0;
    for (const byte of pixels) for (let bit = 0; bit < 8; bit++) lit += (byte >> bit) & 1;
    return lit;
}

test('boots to the desktop and reacts to a button', async () => {
    const flipper = await bootFlipper();
    const desktop = flipper.frame();
    assert.ok(desktop.seq > 0, 'no frame was committed during boot');
    assert.ok(litPixels(desktop.pixels) > 100, 'the desktop is blank');

    flipper.press('ok', 80, 600);
    const menu = flipper.frame();
    assert.ok(menu.seq > desktop.seq, 'ok did not redraw the screen');
    assert.notDeepEqual(menu.pixels, desktop.pixels, 'ok did not open the main menu');
    assert.equal(flipper.crashed, null);
});

test('the firmware clock advances by exactly the time it is given', async () => {
    const flipper = await bootFlipper();
    const { mod } = flipper;
    for (const step of [1, 16, 100]) {
        const before = mod._flipper_tick();
        flipper.run(1000, step);
        assert.equal(mod._flipper_tick() - before, 1000, `1000 ms in steps of ${step} ms`);
    }
});

// a browser gives the firmware time in slices of a display frame. the length of
// a beep must not depend on where the slices fall, or short notes get lost.
test('speaker changes are logged with the tick they happened at, for any step size', async () => {
    const lengths = [];
    for (const step of [1, 16, 50]) {
        const flipper = await bootFlipper({ stepMs: step });
        for (const key of TO_VOLUME) flipper.press(key, 80, 400);
        assert.deepEqual(flipper.speakerEvents(), [], 'something beeped on the way to the volume setting');

        flipper.press('left', 80, 600);
        const events = flipper.speakerEvents();
        assert.equal(events.length, 2, `one beep is a start and a stop, got ${JSON.stringify(events)}`);
        const [start, stop] = events;
        assert.ok(Math.abs(start.frequency - 523.25) < 0.01, `the volume beep is a C5, got ${start.frequency} Hz`);
        assert.ok(start.volume > 0 && start.volume <= 1, `volume ${start.volume}`);
        assert.equal(stop.volume, 0);
        lengths.push(stop.tick - start.tick);
    }
    // 100 ms of sound plus the tick the notification thread needs to wake up
    for (const length of lengths) assert.ok(length >= 100 && length <= 101, `beep lengths ${lengths} ms`);
    assert.equal(new Set(lengths).size, 1, `the beep length depends on the step size: ${lengths}`);
});

test('opening and closing apps over and over leaks no memory and no threads', async () => {
    const flipper = await bootFlipper();
    const { mod } = flipper;
    const cycle = () => {
        // main menu > settings > first entry, then all the way back
        for (const key of ['ok', 'up', 'up', 'ok', 'ok']) flipper.press(key, 80, 300);
        for (let i = 0; i < 4; i++) flipper.press('back', 80, 300);
    };
    // the first rounds fill caches that are kept for good
    for (let i = 0; i < 3; i++) cycle();
    const heap = mod._flipper_heap_used();
    const threads = mod._flipper_thread_count();
    const memory = mod.HEAPU8.length;

    for (let i = 0; i < 20; i++) cycle();
    const grown = mod._flipper_heap_used() - heap;
    assert.ok(grown < 1024, `the firmware heap grew by ${grown} bytes over 20 rounds`);
    assert.equal(mod._flipper_thread_count(), threads, 'threads were left behind');
    assert.equal(mod.HEAPU8.length, memory, 'the webassembly memory grew');
});
