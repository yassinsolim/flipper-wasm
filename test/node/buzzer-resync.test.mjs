// the buzzer's clock alignment: the audio clock advances in blocks while the
// page clock is smooth. a resync must not push a sounding note out of tune
// or re-schedule a stop after its start.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { FlipperBuzzer } from '../../web/demo/flipper-buzzer.js';

class FakeParam {
    constructor() { this.value = 0; this.events = []; }
    setValueAtTime(value, time) { this.events.push({ value, time }); }
    cancelScheduledValues() {}
}
class FakeNode {
    constructor() { this.frequency = new FakeParam(); this.gain = new FakeParam(); }
    connect(next) { return next; }
    start() {}
}
class FakeAudioContext {
    constructor() { this.state = 'running'; this.currentTime = 0; this.sampleRate = 48000; this.destination = {}; this.gains = 0; }
    createOscillator() { return new FakeNode(); }
    createGain() { return new FakeNode(); }
    resume() { return Promise.resolve(); }
    close() { return Promise.resolve(); }
}

function makeBuzzer() {
    const ctx = new FakeAudioContext();
    const clock = { now: 1_000_000 };
    const buzzer = new FlipperBuzzer({ AudioContext: function () { return ctx; }, clock: () => clock.now });
    buzzer.unlock();
    ctx.currentTime = 5;
    return { buzzer, ctx, clock };
}

// real devices: the audio clock runs a little ahead of the page clock and the
// page measures that as a negative offset. it must stay negative, not flip.
test('a resync keeps the offset near where it was, notes stay in step', () => {
    const { buzzer, ctx, clock } = makeBuzzer();
    // steady state: audio at 5.000, page says 1_000_000 → offset = 5000 - 1_000_000
    // the page clock runs 3 ms per audio block here: every play resyncs a little
    for (let i = 0; i < 4; i++) {
        buzzer.play({ frequency: 440 + i, volume: 1, time: clock.now + i * 10 });
        ctx.currentTime += 0.003; // one audio block
        clock.now += 3;
    }
    const first = buzzer.offsetMs;
    for (let i = 0; i < 20; i++) {
        buzzer.play({ frequency: 440, volume: 1, time: clock.now });
        ctx.currentTime += 0.003;
        clock.now += 3;
        if (Math.abs(buzzer.offsetMs - first) > 12) {
            assert.fail(`the offset drifted from ${first} to ${buzzer.offsetMs} after ${i + 1} plays`);
        }
    }
});

test('a stop cannot be scheduled before its start, whatever the clock does', () => {
    const { buzzer, ctx, clock } = makeBuzzer();
    // a 100 ms beep whose start lands while the audio clock stands still
    buzzer.play({ frequency: 523.25, volume: 1, time: clock.now });
    const start = buzzer.level.gain.events[0].time;
    // the stop comes from the firmware 100 ms later, but the audio clock
    // advanced only 3 ms (one block) while the page moved the full 100 ms
    ctx.currentTime += 0.003;
    clock.now += 100;
    buzzer.play({ frequency: 0, volume: 0, time: clock.now });
    const stop = buzzer.level.gain.events[1].time;
    assert.ok(stop > start, `the stop at ${stop} was before the start at ${start}`);
});
