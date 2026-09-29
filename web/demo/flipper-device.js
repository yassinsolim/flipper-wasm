// FlipperDevice: the page-side handle for the webassembly flipper zero firmware.
//
// the firmware runs in its own worker (flipper-worker.js) and is only reached
// through postMessage: input, the lcd canvas, led/vibro state, pause/resume.
//
// buttons send raw press/release like the real switches. the firmware's input
// service turns them into short / long (300 ms) / repeat (every 150 ms) events,
// so long press behaves exactly like the device.

import { FlipperLcd } from './flipper-lcd.js';

export const BUTTONS = ['up', 'down', 'right', 'left', 'ok', 'back'];
const KEY_INDEX = { up: 0, down: 1, right: 2, left: 3, ok: 4, back: 5 };

// the input service debounces for 4 ms, keep very quick taps from vanishing
const MIN_HOLD_MS = 45;

export class FlipperDevice extends EventTarget {
    constructor(options = {}) {
        super();
        this.options = {
            vendorUrl: new URL('./', import.meta.url),
            name: 'Yassin',
            scale: 4,
            debug: false,
            ...options,
        };
        this.lcd = new FlipperLcd({ scale: this.options.scale });
        this.state = 'idle';
        this.led = { red: 0, green: 0, blue: 0, blink: null };
        this.vibrating = false;
        this.frameCount = 0;
        this.worker = null;
        this.pressed = new Map();
        this.pendingRelease = new Map();
    }

    // hi-res lcd canvas, ready to wrap in a CanvasTexture
    get screenCanvas() {
        return this.lcd.canvas;
    }

    start() {
        if (this.worker) return this.ready;
        const base = this.options.vendorUrl;
        this.state = 'booting';
        this.rebooting = false;
        this.worker = new Worker(new URL('flipper-worker.js', base), { type: 'module' });
        this.worker.onmessage = (event) => this.onWorkerMessage(event.data);
        this.worker.onerror = (event) => this.fail(event.message || 'worker error');
        this.ready = new Promise((resolve, reject) => {
            this.resolveReady = resolve;
            this.rejectReady = reject;
        });
        this.worker.postMessage({
            type: 'init',
            moduleUrl: new URL('flipper.mjs', base).href,
            wasmUrl: new URL('flipper.wasm', base).href,
            sdUrl: new URL('sd.img', base).href,
            name: this.options.name,
        });
        this.emit('state', { state: this.state });
        return this.ready;
    }

    // what the device does after "power off": dark screen, back button boots it again
    powerOff() {
        this.releaseAll();
        if (this.worker) this.worker.terminate();
        this.worker = null;
        this.state = 'off';
        this.lcd.setFrame(new Uint8Array(1024));
        this.lcd.setBacklight(0);
        this.lcd.draw();
        this.emit('frame', {});
        this.emit('state', { state: this.state });
    }

    press(button) {
        if (this.state === 'off') {
            if (button === 'back') this.start();
            return;
        }
        if (!(button in KEY_INDEX) || this.pressed.has(button)) return;
        clearTimeout(this.pendingRelease.get(button));
        this.pendingRelease.delete(button);
        this.pressed.set(button, performance.now());
        this.send({ type: 'input', key: KEY_INDEX[button], pressed: true });
        this.emit('button', { button, pressed: true });
    }

    release(button) {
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

    pause() {
        if (this.state !== 'running') return;
        this.releaseAll();
        this.state = 'paused';
        this.send({ type: 'pause' });
        this.emit('state', { state: this.state });
    }

    resume() {
        if (this.state !== 'paused') return;
        this.state = 'running';
        this.send({ type: 'resume' });
        this.emit('state', { state: this.state });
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

    // cold boot with a fresh firmware instance; the lcd canvas (and any texture
    // made from it) is kept
    restart() {
        this.releaseAll();
        if (this.worker) this.worker.terminate();
        this.worker = null;
        this.lcd.setFrame(new Uint8Array(1024));
        this.lcd.setBacklight(0);
        this.lcd.draw();
        this.emit('frame', {});
        return this.start();
    }

    dispose() {
        this.releaseAll();
        if (this.worker) this.worker.terminate();
        this.worker = null;
        this.state = 'disposed';
    }

    send(msg) {
        if (this.worker) this.worker.postMessage(msg);
    }

    emit(type, detail) {
        this.dispatchEvent(new CustomEvent(type, { detail }));
    }

    fail(text) {
        this.state = 'crashed';
        if (this.rejectReady) this.rejectReady(new Error(text));
        this.emit('state', { state: this.state, error: text });
    }

    onWorkerMessage(msg) {
        switch (msg.type) {
            case 'ready':
                this.state = 'running';
                this.resolveReady();
                this.emit('state', { state: this.state });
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
                this.emit('speaker', { frequency: msg.frequency, volume: msg.volume });
                break;
            case 'power':
                if (msg.what === 'reset') {
                    // settings > power > reboot: the firmware stops right after this
                    this.rebooting = true;
                    setTimeout(() => this.restart(), 300);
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

// arrows move, enter/space is ok, backspace is back. escape is left to the host
// by default (the room uses it to leave the device); pass it in backKeys to map it.
export function bindKeyboard(device, target = window, { backKeys = ['Backspace'], okKeys = ['Enter', ' '] } = {}) {
    const map = {
        ArrowUp: 'up',
        ArrowDown: 'down',
        ArrowLeft: 'left',
        ArrowRight: 'right',
    };
    for (const key of okKeys) map[key] = 'ok';
    for (const key of backKeys) map[key] = 'back';

    const down = (event) => {
        const button = map[event.key];
        if (!button) return;
        event.preventDefault();
        if (event.repeat) return; // the firmware makes its own repeats
        device.press(button);
    };
    const up = (event) => {
        const button = map[event.key];
        if (!button) return;
        event.preventDefault();
        device.release(button);
    };
    const blur = () => device.releaseAll();
    target.addEventListener('keydown', down);
    target.addEventListener('keyup', up);
    window.addEventListener('blur', blur);
    return () => {
        target.removeEventListener('keydown', down);
        target.removeEventListener('keyup', up);
        window.removeEventListener('blur', blur);
    };
}

// pause while the page is hidden or the element is off screen
export function autoPause(device, element) {
    let visible = true;
    let onScreen = true;
    const apply = () => {
        if (visible && onScreen) device.resume();
        else device.pause();
    };
    const onVisibility = () => {
        visible = document.visibilityState === 'visible';
        apply();
    };
    document.addEventListener('visibilitychange', onVisibility);
    let observer = null;
    if (element && 'IntersectionObserver' in window) {
        observer = new IntersectionObserver((entries) => {
            onScreen = entries.some((entry) => entry.isIntersecting);
            apply();
        });
        observer.observe(element);
    }
    return () => {
        document.removeEventListener('visibilitychange', onVisibility);
        if (observer) observer.disconnect();
    };
}

function sleep(ms) {
    return new Promise((resolve) => setTimeout(resolve, ms));
}
