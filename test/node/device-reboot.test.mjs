// FlipperDevice's reboot path without a worker or canvas.
// needs a DOM for the lcd canvas: build a minimal one.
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

test('a power reset reboots the device, the old screen stays until then', async () => {
    const device = new FlipperDevice({ sound: false });
    // no real worker: record what spawn created
    let spawns = 0;
    device.spawn = () => { spawns++; device.booted = true; device.setState('running'); device.ready = Promise.resolve(); };
    device.setState('running');
    device.booted = true;
    device.onWorkerMessage({ type: 'power', what: 'reset' });
    assert.equal(device.state, 'running', 'the screen must not go dark for the reboot');
    assert.equal(device.rebooting, true);
    await new Promise((resolve) => setTimeout(resolve, 500));
    assert.equal(spawns, 1, 'the reboot was never finished');
    assert.equal(device.rebooting, false);
});

test('a crash while the firmware is rebooting does not overwrite the reboot', async () => {
    const device = new FlipperDevice({ sound: false });
    let spawns = 0;
    device.spawn = () => { spawns++; device.booted = true; device.setState('running'); device.ready = Promise.resolve(); };
    device.setState('running');
    device.booted = true;
    device.onWorkerMessage({ type: 'power', what: 'reset' });
    device.onWorkerMessage({ type: 'crash', text: 'FuriAssertionFailed', where: 'src' });
    assert.notEqual(device.state, 'crashed', 'a crash during a reboot must not fail the page');
    await new Promise((resolve) => setTimeout(resolve, 500));
    assert.equal(spawns, 1);
});

test('a power reset while the device is disposed never spawns', async () => {
    const device = new FlipperDevice({ sound: false });
    let spawns = 0;
    device.spawn = () => { spawns++; };
    device.setState('running');
    device.booted = true;
    device.onWorkerMessage({ type: 'power', what: 'reset' });
    device.dispose();
    await new Promise((resolve) => setTimeout(resolve, 500));
    assert.equal(spawns, 0, 'a disposed device rebooted anyway');
    assert.notEqual(device.state, 'running');
});

test('a second power reset before the first reboots does not double-restart', async () => {
    const device = new FlipperDevice({ sound: false });
    let spawns = 0;
    device.spawn = () => { spawns++; device.booted = true; device.setState('running'); device.ready = Promise.resolve(); };
    device.setState('running');
    device.booted = true;
    device.onWorkerMessage({ type: 'power', what: 'reset' });
    device.onWorkerMessage({ type: 'power', what: 'reset' });
    await new Promise((resolve) => setTimeout(resolve, 500));
    assert.equal(spawns, 1, 'the second reset restarted a second time');
});
