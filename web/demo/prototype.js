// standalone page for the flipper prototype: lcd, on-screen buttons, keyboard.
import { FlipperDevice, BUTTONS, bindKeyboard, autoPause } from './flipper-device.js';

const params = new URLSearchParams(location.search);
const ui = {
    device: document.getElementById('device'),
    lcdSlot: document.getElementById('lcd-slot'),
    led: document.getElementById('led'),
    state: document.getElementById('state'),
    stats: document.getElementById('stats'),
    pause: document.getElementById('pause'),
    rebootNow: document.getElementById('reboot-now'),
    overlay: document.getElementById('overlay'),
    overlayText: document.getElementById('overlay-text'),
    reboot: document.getElementById('reboot'),
};

let device = null;

function setup() {
    // lcd canvas at device pixel density so pixels stay square and crisp
    const scale = Math.max(4, Math.round(4 * (window.devicePixelRatio || 1)));
    device = new FlipperDevice({ scale, debug: params.has('debug') });
    ui.lcdSlot.replaceChildren(device.screenCanvas);

    device.addEventListener('state', ({ detail }) => {
        const label = detail.state === 'off' ? 'off (press Back to turn on)' : detail.state;
        ui.state.textContent = label;
        ui.pause.textContent = detail.state === 'paused' ? 'Resume' : 'Pause';
        if (detail.state === 'crashed') {
            ui.overlayText.textContent = `Firmware stopped: ${detail.error}`;
            ui.overlay.hidden = false;
        }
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

    // standalone page: escape is also back (the room keeps escape for leaving the device)
    bindKeyboard(device, window, { backKeys: ['Backspace', 'Escape'] });
    autoPause(device, ui.device);
    device.start().catch(() => {});
}

function reboot() {
    ui.overlay.hidden = true;
    device.restart().catch(() => {});
}

let blinkTimer = 0;
function paintLed(led) {
    clearInterval(blinkTimer);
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

// on-screen buttons: pointer down/up map to the physical switch
for (const el of document.querySelectorAll('[data-button]')) {
    const button = el.dataset.button;
    if (!BUTTONS.includes(button)) continue;
    el.addEventListener('pointerdown', (event) => {
        event.preventDefault();
        el.setPointerCapture(event.pointerId);
        device.press(button);
    });
    const up = () => device.release(button);
    el.addEventListener('pointerup', up);
    el.addEventListener('pointercancel', up);
    el.addEventListener('lostpointercapture', up);
    el.addEventListener('contextmenu', (event) => event.preventDefault());
}

ui.pause.addEventListener('click', () => {
    if (device.state === 'paused') device.resume();
    else device.pause();
    ui.pause.blur();
});
ui.rebootNow.addEventListener('click', () => {
    ui.rebootNow.blur();
    reboot();
});
ui.reboot.addEventListener('click', reboot);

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
