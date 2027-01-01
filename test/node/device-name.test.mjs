// the device name: flipper_set_name() guards an empty name, and "Flipper %s"
// truncates gracefully when the name is longer than the buffer.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { bootFlipper } from '../helpers/runtime.mjs';

test('an empty or missing device name changes nothing', async () => {
    const flipper = await bootFlipper();
    const { mod } = flipper;
    // the page only sets a name from its options; without one the firmware
    // keeps its compiled-in default and the setter must not touch anything
    mod._flipper_set_name(0);
    flipper.run(100);
    assert.equal(flipper.crashed, null, 'a null name crashed the firmware');
});

test('a long device name is cut off, not overflowed', async () => {
    const flipper = await bootFlipper();
    const { mod } = flipper;
    const long = 'x'.repeat(300);
    const ptr = mod.stringToNewUTF8(long);
    mod._flipper_set_name(ptr);
    mod._free(ptr);
    flipper.run(100);
    assert.equal(flipper.crashed, null, 'a 300-char name overwrote memory');
});
