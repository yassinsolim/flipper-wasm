// FlipperDevice: the page-side handle for the webassembly flipper zero firmware.
//
// the firmware runs in its own worker (flipper-worker.js) and is only reached
// through postMessage: input, the lcd canvas, led/vibro/speaker state, pause/resume.
//
// buttons send raw press/release like the real switches. the firmware's input
// service turns them into short / long (300 ms) / repeat (every 150 ms) events,
// so long press behaves exactly like the device.

import { FlipperLcd } from './flipper-lcd.js';
import { FlipperBuzzer } from './flipper-buzzer.js';

export const BUTTONS = ['up', 'down', 'right', 'left', 'ok', 'back'];
const KEY_INDEX = { up: 0, down: 1, right: 2, left: 3, ok: 4, back: 5 };

// the input service debounces for 4 ms, keep very quick taps from vanishing
const MIN_HOLD_MS = 45;
// how long a worker gets to save before it is ended anyway
const FLUSH_TIMEOUT_MS = 1500;
// the last frame of a rebooting firmware stays up this long, like the real screen
const REBOOT_DELAY_MS = 300;

const LED_OFF = Object.freeze({ red: 0, green: 0, blue: 0, blink: null });

export class FlipperDevice extends EventTarget {
    constructor(options = {}) {
        super();
        this.options = {
            vendorUrl: new URL('./', import.meta.url),
            name: 'Yassin',
            scale: 4,
            debug: false,
            // settings and progress are saved per key: give two devices on one site different ones
            storageKey: undefined,
            sound: true,
            ...options,
        };
        this.lcd = new FlipperLcd({ scale: this.options.scale });
        this.buzzer = this.options.sound ? new FlipperBuzzer() : null;
        this.state = 'idle';
        this.led = LED_OFF;
        this.vibrating = false;
        this.frameCount = 0;
        this.stats = null;
        // false when the browser refuses to save (private window, blocked site data)
        this.storageAvailable = true;
        this.worker = null;
        this.pressed = new Map();
        this.pendingRelease = new Map();
        // who wants the device paused: it runs only while nobody does
        this.pauseReasons = new Set();
        this.ready = Promise.resolve();
        this.settleReady = null;
        this.booted = false;
        this.rebooting = false;
        this.rebootTimer = 0;
        this.spawnPending = false;
        // start, restart and power off can overlap: only the newest one acts
        this.turn = 0;
        this.stopping = Promise.resolve();
    }

    // hi-res lcd canvas, ready to wrap in a CanvasTexture
    get screenCanvas() {
        return this.lcd.canvas;
    }

    get muted() {
        return !this.buzzer || this.buzzer.muted;
    }

    set muted(value) {
        if (this.buzzer) this.buzzer.muted = value;
    }

    // resolves when the firmware runs, rejects if it cannot be started
    start({ resetStorage = false } = {}) {
        if (this.worker || this.spawnPending) return this.ready;
        if (this.state === 'disposed') return Promise.reject(new Error('the device was disposed'));
        const turn = ++this.turn;
        this.rebooting = false;
        this.booted = false;
        this.spawnPending = true;
        this.ready = new Promise((resolve, reject) => {
            this.settleReady = { resolve, reject };
        });
        // a failed boot is shown through the state event, not as an unhandled rejection
        this.ready.catch(() => {});
        this.setState('booting');
        // the previous firmware saves first, so this one loads what it wrote
        this.stopping.then(() => {
            if (turn === this.turn) this.spawn(resetStorage);
        });
        return this.ready;
    }

    spawn(resetStorage) {
        const base = this.options.vendorUrl;
        const worker = new Worker(new URL('flipper-worker.js', base), { type: 'module' });
        this.spawnPending = false;
        this.worker = worker;
        // a worker that was replaced has nothing more to say
        worker.onmessage = (event) => {
            if (this.worker === worker) this.onWorkerMessage(event.data);
        };
        worker.onerror = (event) => {
            if (this.worker === worker) this.fail(event.message || 'the firmware worker could not be loaded');
        };
        worker.onmessageerror = () => {
            if (this.worker === worker) this.fail('a message from the firmware worker could not be read');
        };
        worker.postMessage({
            type: 'init',
            moduleUrl: new URL('flipper.mjs', base).href,
            wasmUrl: new URL('flipper.wasm', base).href,
            sdUrl: new URL('sd.img', base).href,
            name: this.options.name,
            storageKey: this.options.storageKey,
            resetStorage,
        });
    }

    // ends the running firmware: buttons up, outputs off, worker saved and closed
    shutDown({ save = true } = {}) {
        this.turn++;
        this.spawnPending = false;
        clearTimeout(this.rebootTimer);
        this.rebooting = false;
        this.quiet();
        this.lcd.setFrame(new Uint8Array(1024));
        this.lcd.setBacklight(0);
        this.lcd.draw();
        this.emit('frame', {});
        if (this.settleReady) this.settleReady.reject(new Error('the device was stopped while booting'));
        this.settleReady = null;

        const worker = this.worker;
        this.worker = null;
        if (worker) {
            const flush = save && this.booted;
            this.stopping = this.stopping.then(() => endWorker(worker, flush));
        }
        this.booted = false;
        return this.stopping;
    }

    // everything the firmware was driving goes back to rest
    quiet() {
        for (const timer of this.pendingRelease.values()) clearTimeout(timer);
        const held = new Set([...this.pressed.keys(), ...this.pendingRelease.keys()]);
        this.pressed.clear();
        this.pendingRelease.clear();
        for (const button of held) this.emit('button', { button, pressed: false });
        if (this.buzzer) this.buzzer.silence();
        if (this.led !== LED_OFF) {
            this.led = LED_OFF;
            this.emit('led', this.led);
        }
        if (this.vibrating) {
            this.vibrating = false;
            this.emit('vibro', { on: false });
        }
    }

    // what the device does after "power off": dark screen, back button boots it again
    powerOff() {
        const stopped = this.shutDown();
        this.setState('off');
        return stopped;
    }

    press(button) {
        if (!(button in KEY_INDEX)) return;
        this.unlockSound();
        if (this.state === 'off') {
            if (button === 'back') this.start();
            return;
        }
        // a paused or stopped firmware must not find stale presses when it continues
        if (this.state !== 'running' || this.pressed.has(button)) return;
        clearTimeout(this.pendingRelease.get(button));
        this.pendingRelease.delete(button);
        this.pressed.set(button, performance.now());
        this.send({ type: 'input', key: KEY_INDEX[button], pressed: true });
        this.emit('button', { button, pressed: true });
    }

    release(button) {
        this.unlockSound();
        const since = this.pressed.get(button);
        if (since === undefined) return;
        this.pressed.delete(button);
        const wait = Math.max(0, MIN_HOLD_MS - (performance.now() - since));
        const up = () => {
            this.pendingRelease.delete(button);
            this.send({ type: 'input', key: KEY_INDEX[button], pressed: false });
            this.emit('button', { button, pressed: false });
        };
        if (wait > 0) this.pendingRelease.set(button, setTimeout(up, wait));
        else up();
    }

    releaseAll() {
        for (const button of [...this.pressed.keys()]) this.release(button);
    }

    async tap(button, holdMs = 90) {
        this.press(button);
        await sleep(holdMs);
        this.release(button);
        await sleep(MIN_HOLD_MS);
    }

    // long press: the firmware sees a 300 ms+ hold and fires InputTypeLong itself
    hold(button, holdMs = 700) {
        return this.tap(button, holdMs);
    }

    // browsers only start audio from a real click, tap or key press. press and
    // release are called from those, so this is where sound gets switched on.
    unlockSound() {
        if (!this.buzzer || this.buzzer.unlocked) return;
        const activation = navigator.userActivation;
        if (activation && !activation.isActive) return;
        this.buzzer.unlock();
    }

    // the device runs while nobody wants it paused. each caller pauses and
    // resumes under its own reason, so the page becoming visible again does not
    // undo a pause the user asked for.
    pause(reason = 'user') {
        this.pauseReasons.add(reason);
        if (this.state !== 'running') return;
        this.releaseAll();
        if (this.buzzer) this.buzzer.silence();
        this.send({ type: 'pause' });
        this.setState('paused');
    }

    resume(reason = 'user') {
        this.pauseReasons.delete(reason);
        if (this.state !== 'paused' || this.pauseReasons.size) return;
        this.send({ type: 'resume' });
        this.setState('running');
    }

    setAwake(awake) {
        this.send({ type: 'awake', awake });
    }

    wake() {
        this.send({ type: 'wake' });
    }

    setBattery(percent, usb = false) {
        this.send({ type: 'battery', percent, usb });
    }

    // resolves when everything the firmware wrote so far is saved in the browser
    flush() {
        return this.worker && this.booted ? ask(this.worker, 'flush', 'flushed') : Promise.resolve();
    }

    // cold boot with a fresh firmware instance; the lcd canvas (and any texture
    // made from it) is kept
    restart() {
        this.pauseReasons.delete('user');
        this.shutDown();
        return this.start();
    }

    // forget the saved settings and progress and boot like the first time
    resetStorage() {
        this.pauseReasons.delete('user');
        this.shutDown({ save: false });
        return this.start({ resetStorage: true });
    }

    dispose() {
        this.shutDown();
        if (this.buzzer) this.buzzer.dispose();
        this.setState('disposed');
    }

    send(msg) {
        if (this.worker) this.worker.postMessage(msg);
    }

    emit(type, detail) {
        this.dispatchEvent(new CustomEvent(type, { detail }));
    }

    setState(state, error) {
        if (state === this.state && error === undefined) return;
        this.state = state;
        this.emit('state', error === undefined ? { state } : { state, error });
    }

    fail(text) {
        this.quiet();
        if (this.settleReady) this.settleReady.reject(new Error(text));
        this.settleReady = null;
        this.setState('crashed', text);
    }

    onWorkerMessage(msg) {
        switch (msg.type) {
            case 'ready':
                this.booted = true;
                this.setState('running');
                if (this.settleReady) this.settleReady.resolve();
                this.settleReady = null;
                // asked to pause while it was still booting
                if (this.pauseReasons.size) this.pause([...this.pauseReasons][0]);
                break;
            case 'frame':
                this.frameCount++;
                this.lcd.setFrame(msg.pixels);
                this.lcd.draw();
                this.emit('frame', { seq: msg.seq, orientation: msg.orientation });
                break;
            case 'hw': {
                if (this.lcd.backlight !== msg.backlight) {
                    this.lcd.setBacklight(msg.backlight);
                    this.lcd.draw();
                    this.emit('frame', { backlight: msg.backlight });
                }
                this.led = {
                    red: msg.red,
                    green: msg.green,
                    blue: msg.blue,
                    blink: msg.blinkActive
                        ? {
                              light: msg.blinkLight,
                              brightness: msg.blinkBrightness,
                              onMs: msg.blinkOnMs,
                              periodMs: msg.blinkPeriodMs,
                          }
                        : null,
                };
                this.emit('led', this.led);
                if (msg.vibro !== this.vibrating) {
                    this.vibrating = msg.vibro;
                    this.emit('vibro', { on: msg.vibro });
                }
                break;
            }
            case 'speaker':
                if (this.buzzer && this.state === 'running') this.buzzer.play(msg);
                // time: when it happened, on the performance.timeOrigin + performance.now() clock
                this.emit('speaker', { frequency: msg.frequency, volume: msg.volume, time: msg.time });
                break;
            case 'stats':
                this.stats = { busy: msg.busy, tick: msg.tick, heapUsed: msg.heapUsed, threads: msg.threads };
                this.emit('stats', this.stats);
                break;
            case 'storage':
                this.storageAvailable = msg.available;
                this.emit('storage', { available: msg.available, error: msg.text });
                break;
            case 'power':
                if (msg.what === 'reset') {
                    // settings > power > reboot: the firmware stops right after this
                    this.rebooting = true;
                    this.rebootTimer = setTimeout(() => this.restart(), REBOOT_DELAY_MS);
                } else {
                    this.powerOff();
                }
                break;
            case 'crash':
                if (this.rebooting) break;
                this.fail(`${msg.text} (${msg.where})`);
                break;
            case 'error':
                this.fail(msg.text);
                break;
            case 'log':
                if (this.options.debug) console.log('[flipper]', msg.text);
                break;
        }
    }
}

// one request to a worker, answered by a message of replyType with the same id
let nextAskId = 1;
function ask(worker, type, replyType, timeoutMs = FLUSH_TIMEOUT_MS) {
    return new Promise((resolve) => {
        const id = nextAskId++;
        const done = () => {
            clearTimeout(timer);
            worker.removeEventListener('message', onMessage);
            resolve();
        };
        const onMessage = (event) => {
            if (event.data.type === replyType && event.data.id === id) done();
        };
        const timer = setTimeout(done, timeoutMs);
        worker.addEventListener('message', onMessage);
        worker.postMessage({ type, id });
    });
}

// ending a worker drops its unfinished indexeddb writes, so let it save first
async function endWorker(worker, save) {
    if (save) await ask(worker, 'flush', 'flushed');
    worker.terminate();
}

const EDITABLE = new Set(['INPUT', 'TEXTAREA', 'SELECT']);

// is the user typing into something on the host page?
function isEditing(element) {
    return element instanceof HTMLElement && (EDITABLE.has(element.tagName) || element.isContentEditable);
}

// would this key activate the focused control (a button, a link...)?
function activatesFocus(element, key) {
    if (key !== 'Enter' && key !== ' ') return false;
    return element instanceof Element && !!element.closest('button, a[href], summary, [role="button"], [role="link"]');
}

// arrows move, enter/space is ok, backspace is back. escape is left to the host
// by default (the room uses it to leave the device); pass it in backKeys to map it.
//
// keys the page itself needs are left alone: anything with ctrl/alt/meta
// (alt+left is "history back"), typing in a form field, and enter/space on a
// focused button or link.
export function bindKeyboard(device, target = window, { backKeys = ['Backspace'], okKeys = ['Enter', ' '] } = {}) {
    const map = {
        ArrowUp: 'up',
        ArrowDown: 'down',
        ArrowLeft: 'left',
        ArrowRight: 'right',
    };
    for (const key of okKeys) map[key] = 'ok';
    for (const key of backKeys) map[key] = 'back';

    // physical key -> device button, for the keys that are down right now
    const held = new Map();

    const down = (event) => {
        const button = map[event.key];
        if (!button) return;
        if (event.ctrlKey || event.altKey || event.metaKey) return;
        if (isEditing(event.target) || activatesFocus(event.target, event.key)) return;
        event.preventDefault();
        if (event.repeat) return; // the firmware makes its own repeats
        held.set(event.code, button);
        device.press(button);
    };
    const up = (event) => {
        // only keys that went down as device buttons: the rest still belong to the page
        const button = held.get(event.code);
        if (!button) return;
        held.delete(event.code);
        event.preventDefault();
        // enter and space are both ok: the button stays down until both are up
        if (![...held.values()].includes(button)) device.release(button);
    };
    const blur = () => {
        held.clear();
        device.releaseAll();
    };
    target.addEventListener('keydown', down);
    target.addEventListener('keyup', up);
    window.addEventListener('blur', blur);
    return () => {
        target.removeEventListener('keydown', down);
        target.removeEventListener('keyup', up);
        window.removeEventListener('blur', blur);
    };
}

// pause while the page is hidden or the element is off screen. a pause the
// user asked for with device.pause() stays in place.
export function autoPause(device, element) {
    let visible = document.visibilityState !== 'hidden';
    let onScreen = true;
    const apply = () => {
        if (visible && onScreen) device.resume('hidden');
        else device.pause('hidden');
    };
    const onVisibility = () => {
        visible = document.visibilityState !== 'hidden';
        apply();
    };
    document.addEventListener('visibilitychange', onVisibility);
    let observer = null;
    if (element && 'IntersectionObserver' in window) {
        observer = new IntersectionObserver((entries) => {
            // the newest entry is the current truth
            onScreen = entries[entries.length - 1].isIntersecting;
            apply();
        });
        observer.observe(element);
    }
    apply();
    return () => {
        document.removeEventListener('visibilitychange', onVisibility);
        if (observer) observer.disconnect();
        device.resume('hidden');
    };
}

function sleep(ms) {
    return new Promise((resolve) => setTimeout(resolve, ms));
}
