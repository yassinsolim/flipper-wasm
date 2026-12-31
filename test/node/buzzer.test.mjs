// the buzzer against a recording stand-in for web audio: what gets scheduled, and when.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { FlipperBuzzer, speakerLoudness } from '../../web/demo/flipper-buzzer.js';

class FakeParam {
    constructor(log, name) {
        this.log = log;
        this.name = name;
        this.value = 0;
    }
    setValueAtTime(value, time) {
        this.log.push({ param: this.name, value, time });
    }
    cancelScheduledValues(time) {
        this.log.push({ param: this.name, cancelFrom: time });
    }
}

class FakeNode {
    constructor(log, name) {
        this.gain = new FakeParam(log, `${name}.gain`);
        this.frequency = new FakeParam(log, `${name}.frequency`);
        this.started = false;
    }
    connect(next) {
        return next;
    }
    start() {
        this.started = true;
    }
}

// like a browser: suspended until resume() is called from a user gesture
function fakeAudio() {
    const made = [];
    class FakeAudioContext {
        constructor() {
            this.log = [];
            this.state = 'suspended';
            this.currentTime = 0;
            this.sampleRate = 48000;
            this.destination = {};
            this.gains = 0;
            made.push(this);
        }
        createOscillator() {
            return new FakeNode(this.log, 'oscillator');
        }
        createGain() {
            return new FakeNode(this.log, this.gains++ === 0 ? 'level' : 'master');
        }
        resume() {
            this.state = 'running';
            return Promise.resolve();
        }
        close() {
            this.state = 'closed';
            return Promise.resolve();
        }
    }
    return { FakeAudioContext, made };
}

function unlockedBuzzer(options = {}) {
    const { FakeAudioContext, made } = fakeAudio();
    const clock = { now: 1_000_000 };
    const buzzer = new FlipperBuzzer({ AudioContext: FakeAudioContext, clock: () => clock.now, ...options });
    buzzer.unlock();
    const ctx = made[0];
    ctx.currentTime = 5;
    ctx.log.length = 0;
    return { buzzer, ctx, clock };
}

const levels = (ctx) => ctx.log.filter((entry) => entry.param === 'level.gain' && 'value' in entry);

test('nothing is created or played before a user gesture unlocked audio', () => {
    const { FakeAudioContext, made } = fakeAudio();
    const buzzer = new FlipperBuzzer({ AudioContext: FakeAudioContext, clock: () => 0 });
    assert.equal(buzzer.available, true);
    assert.equal(buzzer.unlocked, false);
    buzzer.play({ frequency: 440, volume: 1, time: 0 });
    assert.equal(made.length, 0, 'an AudioContext made before a gesture is blocked by the browser, with a warning');

    assert.equal(buzzer.unlock(), true);
    assert.equal(buzzer.unlocked, true);
    buzzer.unlock();
    assert.equal(made.length, 1, 'unlocking twice made a second AudioContext');
});

test('a browser without web audio is not an error', () => {
    const buzzer = new FlipperBuzzer({ AudioContext: undefined, clock: () => 0 });
    assert.equal(buzzer.available, false);
    assert.equal(buzzer.unlock(), false);
    buzzer.play({ frequency: 440, volume: 1, time: 0 });
    buzzer.silence();
    buzzer.muted = true;
    buzzer.dispose();
});

// snake's game over jingle: three 10 ms notes 10 ms apart. the worker hands
// them over in one burst after a 16 ms step, or later when the page is busy.
test('short notes delivered in one late burst keep their length and spacing', () => {
    const { buzzer, ctx, clock } = unlockedBuzzer();
    const start = clock.now - 40;
    const notes = [];
    for (let i = 0; i < 3; i++) {
        notes.push({ frequency: 880 + i * 100, volume: 1, time: start + i * 20 });
        notes.push({ frequency: 0, volume: 0, time: start + i * 20 + 10 });
    }
    for (const note of notes) buzzer.play(note);

    const scheduled = levels(ctx);
    assert.equal(scheduled.length, 6);
    for (let i = 0; i < 6; i++) {
        const expected = scheduled[0].time + i * 0.01;
        assert.ok(Math.abs(scheduled[i].time - expected) < 1e-6, `change ${i} at ${scheduled[i].time}, expected ${expected}`);
        assert.equal(scheduled[i].value > 0, i % 2 === 0, `change ${i} should ${i % 2 ? 'stop' : 'start'} a note`);
    }
    assert.ok(scheduled[0].time >= ctx.currentTime, 'a note was scheduled in the past, where it would be cut short');
    assert.ok(scheduled[0].time - ctx.currentTime < 0.1, 'a note is played more than 100 ms after it happened');

    const pitches = ctx.log.filter((entry) => entry.param === 'oscillator.frequency').map((entry) => entry.value);
    assert.deepEqual(pitches, [880, 980, 1080]);
});

// the audio clock moves in blocks of about 3 ms while the page clock is smooth
test('a note keeps its length when the audio clock stands still between its start and stop', () => {
    const { buzzer, ctx, clock } = unlockedBuzzer();
    buzzer.play({ frequency: 523.25, volume: 0.5, time: clock.now });
    clock.now += 2.5;
    buzzer.play({ frequency: 0, volume: 0, time: clock.now - 2.5 + 100 });
    const [on, off] = levels(ctx);
    assert.ok(Math.abs(off.time - on.time - 0.1) < 1e-6, `a 100 ms beep lasts ${(off.time - on.time) * 1000} ms`);
    assert.equal(ctx.currentTime, 5);
});

test('the volume setting follows the loudness of the real pwm speaker', () => {
    assert.equal(speakerLoudness(0), 0);
    assert.ok(Math.abs(speakerLoudness(1) - 1) < 1e-9);
    let last = 0;
    for (let v = 0.1; v <= 1.0001; v += 0.1) {
        const loudness = speakerLoudness(v);
        assert.ok(loudness > last, `volume ${v.toFixed(1)} is not louder than the step below it`);
        last = loudness;
    }
    // the firmware cubes the volume: half volume is much quieter than half loudness
    assert.ok(speakerLoudness(0.5) < 0.25);

    const { buzzer, ctx, clock } = unlockedBuzzer({ gain: 0.2 });
    buzzer.play({ frequency: 440, volume: 1, time: clock.now });
    assert.ok(Math.abs(levels(ctx)[0].value - 0.2) < 1e-9, 'full volume must play at the configured gain');
});

test('silence drops everything that was scheduled and closes the gate now', () => {
    const { buzzer, ctx, clock } = unlockedBuzzer();
    buzzer.play({ frequency: 440, volume: 1, time: clock.now });
    ctx.log.length = 0;
    buzzer.silence();
    assert.deepEqual(ctx.log.filter((entry) => entry.param === 'level.gain'), [
        { param: 'level.gain', cancelFrom: 5 },
        { param: 'level.gain', value: 0, time: 5 },
    ]);
});

test('mute closes the master gain, also when set before audio was unlocked', () => {
    const { buzzer, ctx } = unlockedBuzzer();
    buzzer.muted = true;
    assert.deepEqual(ctx.log.at(-1), { param: 'master.gain', value: 0, time: 5 });
    buzzer.muted = false;
    assert.deepEqual(ctx.log.at(-1), { param: 'master.gain', value: 1, time: 5 });

    const { FakeAudioContext } = fakeAudio();
    const early = new FlipperBuzzer({ AudioContext: FakeAudioContext, clock: () => 0 });
    early.muted = true;
    early.unlock();
    assert.equal(early.master.gain.value, 0);
    assert.equal(early.level.gain.value, 0, 'the oscillator must start gated off');
});
