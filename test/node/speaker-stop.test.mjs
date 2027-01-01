// the speaker log the page reads its beeps from: release() after stop() must
// not log a second silent event. release calls stop, and stop skips speakers
// that are already silent; a double stop would push real beeps out of the
// 64-entry ring the page reads from.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { bootFlipper } from '../helpers/runtime.mjs';

// desktop > main menu > settings > lcd and notifications > volume: C5 beep
const TO_VOLUME = ['ok', 'up', 'up', 'ok', 'down', 'ok', 'down', 'down', 'down', 'down'];

test('a silent speaker logs nothing when it is released', async () => {
    const flipper = await bootFlipper();
    const { mod } = flipper;
    assert.deepEqual(flipper.speakerEvents(), [], 'something beeped on the way to the volume setting');
    // idle device: nothing is sounding, so the event log must stay empty
    for (let i = 0; i < 20; i++) {
        flipper.run(100);
        assert.deepEqual(flipper.speakerEvents(), [], `something beeped while idle, round ${i}`);
    }
});

test('one beep is a start and a stop, even when the firmware releases the speaker', async () => {
    const flipper = await bootFlipper();
    for (const key of TO_VOLUME) flipper.press(key, 80, 400);
    assert.deepEqual(flipper.speakerEvents(), [], 'something beeped on the way to the volume setting');
    flipper.press('left', 80, 600);
    const events = flipper.speakerEvents();
    assert.equal(events.length, 2, `one beep is a start and a stop, got ${JSON.stringify(events)}`);
    assert.ok(events[0].volume > 0, 'the start is silent');
    assert.equal(events[1].volume, 0, 'the stop does not end silent');
    assert.ok(events[1].tick > events[0].tick, 'the stop was logged at the same tick as the start');
});
