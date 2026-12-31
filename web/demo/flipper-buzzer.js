// plays the firmware's piezo speaker through web audio.
//
// the firmware drives the speaker with a pwm square wave: a frequency and a
// volume of 0..1. the worker reports every change with the moment it happened
// in the firmware, so notes are scheduled on the audio clock a little in the
// future and keep their exact length, whatever the page was busy with.

// how far ahead of real time sound is scheduled: longer than a worker step plus
// a late message, short enough that a beep still feels tied to the button
const LOOKAHEAD_MS = 60;
// a full scale square wave is unpleasantly loud next to other web content
const MAX_GAIN = 0.18;
// if the audio clock and the page clock drift further apart than this, line them up again
const RESYNC_MS = 10;

// the firmware cubes the volume and sets the pwm duty to half of that. the
// fundamental of a pulse wave with duty d is sin(pi * d), so this is how loud
// a volume setting sounds relative to full volume.
export function speakerLoudness(volume) {
    const v = Math.min(1, Math.max(0, Number(volume) || 0));
    return Math.sin((Math.PI / 2) * v * v * v);
}

function pageClock() {
    return performance.timeOrigin + performance.now();
}

export class FlipperBuzzer {
    constructor({
        AudioContext = globalThis.AudioContext || globalThis.webkitAudioContext,
        clock = pageClock,
        lookaheadMs = LOOKAHEAD_MS,
        gain = MAX_GAIN,
    } = {}) {
        this.AudioContext = AudioContext;
        this.clock = clock;
        this.lookaheadMs = lookaheadMs;
        this.gain = gain;
        this.ctx = null;
        this.oscillator = null;
        this.level = null;
        this.master = null;
        this.offsetMs = null;
        this.isMuted = false;
    }

    // false where the browser has no web audio at all
    get available() {
        return typeof this.AudioContext === 'function';
    }

    // true once sound can actually come out
    get unlocked() {
        return !!this.ctx && this.ctx.state === 'running';
    }

    get muted() {
        return this.isMuted;
    }

    set muted(value) {
        this.isMuted = !!value;
        if (this.master) this.master.gain.setValueAtTime(this.isMuted ? 0 : 1, this.ctx.currentTime);
    }

    // browsers only let audio start from a click, tap or key press: call this
    // from one. safe to call again and again.
    unlock() {
        if (!this.available) return false;
        if (!this.ctx) {
            try {
                this.ctx = new this.AudioContext({ latencyHint: 'interactive' });
            } catch {
                this.AudioContext = null;
                return false;
            }
            // one oscillator runs for good and a gain gates it, so a note is
            // two scheduled values and nothing has to be created per beep
            this.oscillator = this.ctx.createOscillator();
            this.oscillator.type = 'square';
            this.level = this.ctx.createGain();
            this.level.gain.value = 0;
            this.master = this.ctx.createGain();
            this.master.gain.value = this.isMuted ? 0 : 1;
            this.oscillator.connect(this.level).connect(this.master).connect(this.ctx.destination);
            this.oscillator.start();
        }
        if (this.ctx.state === 'suspended') {
            const resumed = this.ctx.resume();
            if (resumed && resumed.catch) resumed.catch(() => {});
        }
        return true;
    }

    // seconds on the audio clock for a moment on the page clock
    audioTime(time) {
        const now = this.ctx.currentTime;
        if (time === undefined) return now;
        // currentTime moves in blocks of about 3 ms, so the difference between
        // the two clocks is noisy downwards: the largest one seen is the true one
        const offset = now * 1000 - this.clock();
        if (this.offsetMs === null || Math.abs(offset - this.offsetMs) > RESYNC_MS || offset > this.offsetMs) {
            this.offsetMs = offset;
        }
        return Math.max(now, (time + this.lookaheadMs + this.offsetMs) / 1000);
    }

    // { frequency, volume, time }: a speaker change from the firmware. frequency
    // 0 is silence. time is on the performance.timeOrigin + performance.now()
    // clock; without one the change happens right away.
    play({ frequency, volume, time }) {
        if (!this.unlocked) return;
        const at = this.audioTime(time);
        const loudness = frequency > 0 ? speakerLoudness(volume) : 0;
        if (loudness > 0) {
            const highest = this.ctx.sampleRate / 2;
            this.oscillator.frequency.setValueAtTime(Math.min(frequency, highest), at);
        }
        this.level.gain.setValueAtTime(loudness * this.gain, at);
    }

    // stop now and drop what was scheduled: the device was paused, crashed or rebooted
    silence() {
        if (!this.ctx) return;
        const now = this.ctx.currentTime;
        this.level.gain.cancelScheduledValues(now);
        this.level.gain.setValueAtTime(0, now);
        this.oscillator.frequency.cancelScheduledValues(now);
        this.offsetMs = null;
    }

    dispose() {
        if (!this.ctx) return;
        const closed = this.ctx.close();
        if (closed && closed.catch) closed.catch(() => {});
        this.ctx = null;
        this.oscillator = null;
        this.level = null;
        this.master = null;
    }
}
