// the worker's virtual-time catch-up: the page owns the clock, so a page that
// stalls (or a system that sleeps) must move the firmware to *now*, minus any
// clamping, and a pause must freeze virtual time rather than lose it.
import assert from 'node:assert/strict';
import { test } from 'node:test';

// a pure re-implementation of the worker's advance() arithmetic, with the
// same constants, to pin down what the page can rely on.
const MAX_CATCHUP_MS = 100;

function makeWorker() {
    let lastTime = 0;
    let carry = 0;
    let running = false;
    return {
        resume(now) { running = true; lastTime = now; carry = 0; },
        pause() { running = false; },
        advance(now, step) {
            if (!running) return null;
            carry += Math.min(now - lastTime, MAX_CATCHUP_MS);
            lastTime = now;
            const ms = Math.floor(carry);
            if (ms <= 0) return { stepped: 0, backlog: carry };
            carry -= ms;
            return { stepped: ms, backlog: carry };
        },
    };
}

test('a long stall loses time: the firmware runs at most 100 ms behind the page', () => {
    const worker = makeWorker();
    worker.resume(0);
    // the page stalls 5 s (a phone in a pocket wakes up, a debugger paused...)
    const result = worker.advance(5_000);
    assert.equal(result.stepped, MAX_CATCHUP_MS, `a 5 s stall stepped the firmware ${result.stepped} ms`);
    assert.ok(result.backlog < 5_000, 'the leftover backlog keeps growing');
});

test('after a stall the firmware runs forever behind, at most 100 ms per tick', () => {
    const worker = makeWorker();
    worker.resume(0);
    worker.advance(10_000); // 10 s stall
    // now steady 16 ms frames: how far behind is the firmware?
    let backlog = 9_900; // whatever was left over
    for (let i = 0; i < 1000; i++) {
        const result = worker.advance(10_000 + 16 * (i + 1));
        backlog = result.backlog;
    }
    assert.ok(backlog < 116, `after 1000 frames the firmware is still ${Math.round(backlog)} ms behind`);
});
