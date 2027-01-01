// the haptic channel: the page only sees 'vibro' events when the state really
// changes, and a notification that turns the motor on must be followed by one
// that turns it off again (otherwise the page would buzz forever).
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { bootFlipper } from '../helpers/runtime.mjs';

// read the raw hw state the page is sent, without the dedup the page does
function vibro(flipper) {
    const ptr = flipper.mod._flipper_hw_state();
    return flipper.mod.HEAPU8[ptr + 11] === 1; // layout matches wasm_hw_state.h
}

test('nothing vibrates on the way to the settings and back', async () => {
    const flipper = await bootFlipper();
    assert.equal(vibro(flipper), false, 'the desktop idles with the motor off');
    for (let i = 0; i < 10; i++) {
        flipper.press('down', 60, 200);
        assert.equal(vibro(flipper), false, `the motor ran while navigating, press ${i}`);
    }
});

test('a notification leaves the motor off when it is over', async () => {
    const flipper = await bootFlipper();
    // drive the notification service the way the room apps do: one short buzz
    for (const key of ['ok', 'up', 'up', 'up', 'ok', 'up', 'up', 'up']) flipper.press(key, 80, 300);
    // whatever happened in between: after the sequence the motor is off again
    flipper.run(500);
    assert.equal(vibro(flipper), false, 'the motor was left on');
});
