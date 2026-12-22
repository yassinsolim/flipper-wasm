// standalone page for the flipper prototype: lcd, on-screen buttons, keyboard.
import { FlipperDevice, BUTTONS, bindKeyboard, autoPause } from './flipper-device.js';
import { LCD_WIDTH, LCD_HEIGHT } from './flipper-lcd.js';

const params = new URLSearchParams(location.search);
const ui = {
    device: document.getElementById('device'),
    lcdSlot: document.getElementById('lcd-slot'),
    led: document.getElementById('led'),
    state: document.getElementById('state'),
    stats: document.getElementById('stats'),
    pause: document.getElementById('pause'),
    rebootNow: document.getElementById('reboot-now'),
    mute: document.getElementById('mute'),
    resetNow: document.getElementById('reset-now'),
    storageNote: document.getElementById('storage-note'),
    overlay: document.getElementById('overlay'),
    overlayText: document.getElementById('overlay-text'),
    reboot: document.getElementById('reboot'),
    reset: document.getElementById('reset'),
};

const MUTE_KEY = 'flipper-wasm:muted';

// site data can be blocked: then the choice just lasts until the page closes
function savedMute() {
    try {
        return localStorage.getItem(MUTE_KEY) === '1';
    } catch {
        return false;
    }
}

function saveMute(muted) {
    try {
        localStorage.setItem(MUTE_KEY, muted ? '1' : '0');
    } catch {
        // nothing to do about it
    }
}

let device = null;

// the css decides how wide the screen may be. the lcd then takes the largest
// size at which each of its pixels covers a whole number of screen pixels, so
// the picture stays even and sharp on any display density and page width.
function fitLcd() {
    const density = window.devicePixelRatio || 1;
    const room = ui.lcdSlot.clientWidth;
    if (!room) return;
    const scale = Math.max(1, Math.floor((room * density) / LCD_WIDTH + 0.01));
    device.lcd.setScale(scale);
    const canvas = device.screenCanvas;
    canvas.style.width = `${(LCD_WIDTH * scale) / density}px`;
    canvas.style.height = `${(LCD_HEIGHT * scale) / density}px`;
}

function setup() {
    device = new FlipperDevice({ debug: params.has('debug') });
    device.muted = savedMute();
    ui.lcdSlot.replaceChildren(device.screenCanvas);
    fitLcd();
    new ResizeObserver(fitLcd).observe(ui.lcdSlot);
    window.addEventListener('resize', fitLcd);

    if (device.buzzer && device.buzzer.available) {
        ui.mute.hidden = false;
        ui.mute.setAttribute('aria-pressed', String(device.muted));
    }

    device.addEventListener('state', ({ detail }) => {
        paintStatus();

        const crashed = detail.state === 'crashed';
        if (crashed) ui.overlayText.textContent = `Firmware stopped: ${detail.error}`;
        if (ui.overlay.hidden === crashed) {
            ui.overlay.hidden = !crashed;
            // the way out must be one key press away
            if (crashed) ui.reboot.focus();
        }

        // a frozen firmware does not blink
        if (detail.state === 'running') paintLed(device.led);
        else stopBlink();
    });

    device.addEventListener('frame', () => {
        ui.lcdSlot.classList.toggle('dim', device.lcd.backlight < 40);
    });

    device.addEventListener('led', ({ detail }) => paintLed(detail));
    device.addEventListener('vibro', ({ detail }) => ui.device.classList.toggle('vibrating', detail.on));
    device.addEventListener('button', ({ detail }) => {
        const el = ui.device.querySelector(`[data-button="${detail.button}"]`);
        if (el) el.classList.toggle('pressed', detail.pressed);
    });
    device.addEventListener('storage', ({ detail }) => {
        ui.storageNote.hidden = detail.available;
    });

    // standalone page: escape is also back (the room keeps escape for leaving the device)
    bindKeyboard(device, window, { backKeys: ['Backspace', 'Escape'] });
    autoPause(device, ui.device);
    device.start();
}

// the device also pauses by itself while it cannot be seen. the button only
// speaks for the pause the user asked for.
function paintStatus() {
    const state = device.state;
    const byUser = device.pauseReasons.has('user');
    let label = state;
    if (state === 'off') label = 'off (press Back to turn on)';
    else if (state === 'paused' && !byUser) label = 'paused (not visible)';
    ui.state.textContent = label;
    ui.pause.textContent = byUser ? 'Resume' : 'Pause';
    ui.pause.disabled = state !== 'running' && state !== 'paused';
}

function reboot() {
    device.restart();
}

function resetSavedData() {
    if (!window.confirm('Forget the saved settings and progress of this Flipper and reboot it?')) return;
    ui.storageNote.hidden = true;
    device.resetStorage();
}

let blinkTimer = 0;
function stopBlink() {
    clearInterval(blinkTimer);
    blinkTimer = 0;
}

function paintLed(led) {
    stopBlink();
    const solid = `rgb(${led.red}, ${led.green}, ${led.blue})`;
    const lit = led.red || led.green || led.blue;
    const apply = (on, color) => {
        ui.led.style.background = on ? color : '#3a3a3a';
        ui.led.style.boxShadow = on ? `0 0 8px ${color}` : 'none';
    };
    if (led.blink && led.blink.periodMs > 0) {
        const b = led.blink.brightness;
        const color = `rgb(${led.blink.light & 1 ? b : 0}, ${led.blink.light & 2 ? b : 0}, ${led.blink.light & 4 ? b : 0})`;
        let phase = 0;
        blinkTimer = setInterval(() => {
            phase = (phase + 20) % led.blink.periodMs;
            apply(phase < led.blink.onMs, color);
        }, 20);
    } else {
        apply(lit, solid);
    }
}

// a mouse click must not move the keyboard focus onto a button: enter and space
// are the device's ok key and would start triggering that button instead.
// tab still reaches every button.
function keepFocus(el) {
    el.addEventListener('mousedown', (event) => event.preventDefault());
}

// on-screen buttons: pointer down/up map to the physical switch
for (const el of document.querySelectorAll('[data-button]')) {
    const button = el.dataset.button;
    if (!BUTTONS.includes(button)) continue;
    keepFocus(el);
    el.addEventListener('pointerdown', (event) => {
        if (event.pointerType === 'mouse' && event.button !== 0) return;
        event.preventDefault();
        // keeps the button down when the finger slides off it
        if (el.setPointerCapture && event.isTrusted) el.setPointerCapture(event.pointerId);
        device.press(button);
    });
    const up = () => device.release(button);
    el.addEventListener('pointerup', up);
    el.addEventListener('pointercancel', up);
    el.addEventListener('lostpointercapture', up);
    el.addEventListener('contextmenu', (event) => event.preventDefault());

    // reached with tab: enter or space holds the switch down like a finger would
    const isActivation = (event) =>
        (event.key === 'Enter' || event.key === ' ') && !event.ctrlKey && !event.altKey && !event.metaKey;
    el.addEventListener('keydown', (event) => {
        if (!isActivation(event)) return;
        event.preventDefault();
        if (!event.repeat) device.press(button);
    });
    el.addEventListener('keyup', (event) => {
        if (event.key !== 'Enter' && event.key !== ' ') return;
        event.preventDefault();
        device.release(button);
    });
    el.addEventListener('blur', up);
}

for (const el of [ui.pause, ui.rebootNow, ui.mute, ui.resetNow]) keepFocus(el);

ui.pause.addEventListener('click', () => {
    if (device.pauseReasons.has('user')) device.resume();
    else device.pause();
    paintStatus();
});
ui.rebootNow.addEventListener('click', reboot);
ui.reboot.addEventListener('click', reboot);
ui.resetNow.addEventListener('click', resetSavedData);
ui.reset.addEventListener('click', resetSavedData);
ui.mute.addEventListener('click', () => {
    device.muted = !device.muted;
    saveMute(device.muted);
    ui.mute.setAttribute('aria-pressed', String(device.muted));
});

// frames per second of committed lcd frames, a rough activity meter
let lastCount = 0;
setInterval(() => {
    if (!device) return;
    const fps = device.frameCount - lastCount;
    lastCount = device.frameCount;
    ui.stats.textContent = device.state === 'running' ? `${fps} lcd frames/s` : '';
}, 1000);

setup();
window.flipper = () => device;
