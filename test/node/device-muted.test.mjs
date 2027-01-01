// FlipperDevice without sound: the muted flag must be harmless, not a crash.
import assert from 'node:assert/strict';
import { test } from 'node:test';
class StubCanvas {
    constructor() { this.width = 0; this.height = 0; }
    getContext() {
        return {
            createImageData: (w, h) => ({ data: new Uint8ClampedArray(w * h * 4) }),
            putImageData: () => {},
        };
    }
}
globalThis.document = {
    createElement: () => new StubCanvas(),
    visibilityState: 'visible',
    addEventListener: () => {},
    removeEventListener: () => {},
};
globalThis.window = globalThis;

const { FlipperDevice } = await import('../../web/demo/flipper-device.js');

test('a device without sound is always muted and can be muted by the page', () => {
    const device = new FlipperDevice({ sound: false });
    assert.equal(device.muted, true, 'no speaker: there is nothing to hear');
    device.muted = true;
    assert.equal(device.muted, true);
    device.muted = false;
    assert.equal(device.muted, true, 'unmuting a silent device unmuted nothing');
});
