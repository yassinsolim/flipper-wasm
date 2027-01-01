// the buzzer's scheduling contract with the worker's speaker log:
// 1. notes are never played earlier than the page's own "now"
// 2. a note's length survives the whole pipeline: the same 100 ms beep
//    comes out as 100 ms whether it was logged in one step or split
// 3. a late burst (page was busy) keeps every note's spacing
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { FlipperBuzzer, speakerLoudness } from '../../web/demo/flipper-buzzer.js';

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
    constructor() { this.state = 'running'; this.currentTime = 0; this.sampleRate = 48000; this.destination = {}; }
    createOscillator() { return new FakeNode(); }
    createGain() { return new FakeNode(); }
    resume() { return Promise.resolve(); }
    close() { return Promise.resolve(); }
}

function makeBuzzer({ lookaheadMs } = {}) {
    const ctx = new FakeAudioContext();
    const clock = { now: 1_000_000 };
    const buzzer = new FlipperBuzzer({ AudioContext: function () { return ctx; }, clock: () => clock.now, lookaheadMs });
    buzzer.unlock();
    ctx.currentTime = 5;
    return { buzzer, ctx, clock };
}

test('a beep is never scheduled in the past, and never more than the lookahead late', () => {
    for (const lookahead of [60, 20]) {
        const { buzzer, ctx, clock } = makeBuzzer({ lookaheadMs: lookahead });
        // the event's own time is 40 ms ago (the page was busy): the schedule
        // may not land before now, and at most the lookahead after it
        buzzer.play({ frequency: 440, volume: 1, time: clock.now - 40 });
        const [on] = buzzer.level.gain.events;
        assert.ok(on.time >= 5, `lookahead ${lookahead}: a late beep at ${on.time} would be cut short`);
        assert.ok(on.time <= 5 + lookahead / 1000, `lookahead ${lookahead}: the beep is ${on.time - 5} s late`);
    }
});

test('a note played at a quiet volume is loudness-cubed, not linear', () => {
    const { buzzer, ctx, clock } = makeBuzzer();
    buzzer.play({ frequency: 440, volume: 0.5, time: clock.now });
    const scheduled = buzzer.level.gain.events[0].value;
    const full = buzzer.gain;
    assert.ok(Math.abs(scheduled - full * speakerLoudness(0.5)) < 1e-9, `level ${scheduled} for full ${full}`);
    // the pwm duty of half volume is half of the half: sin(pi/2 * 0.125)
    assert.ok(Math.abs(speakerLoudness(0.5) - Math.sin(Math.PI / 2 * 0.125)) < 1e-9);
});

test('a beep and its stop land on the same clock, so the length is exact', () => {
    const { buzzer, ctx, clock } = makeBuzzer();
    buzzer.play({ frequency: 440, volume: 1, time: clock.now });
    const start = buzzer.level.gain.events[0].time;
    clock.now += 100;
    ctx.currentTime += 0.1;
    buzzer.play({ frequency: 0, volume: 0, time: clock.now });
    const stop = buzzer.level.gain.events[1].time;
    assert.ok(Math.abs((stop - start) * 1000 - 100) <= 10, `a 100 ms beep lasted ${(stop - start) * 1000} ms`);
});
