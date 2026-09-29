// draws the flipper's 128x64 framebuffer like the real backlit st7567 lcd.
// the framebuffer is u8g2's tile layout: 8 pages of 128 bytes, bit 0 of each
// byte is the top pixel of that page.

export const LCD_WIDTH = 128;
export const LCD_HEIGHT = 64;

// measured by eye against photos of the device: warm orange backlight, near black ink
const LIT = { bg: [255, 138, 22], ghost: [246, 130, 18], gap: [236, 122, 16], ink: [26, 16, 6] };
const DARK = { bg: [58, 42, 26], ghost: [56, 40, 25], gap: [52, 37, 23], ink: [20, 14, 8] };

function mix(a, b, t) {
    return [0, 1, 2].map((i) => Math.round(a[i] + (b[i] - a[i]) * t));
}

export function pixelAt(pixels, x, y) {
    return (pixels[(y >> 3) * LCD_WIDTH + x] >> (y & 7)) & 1;
}

export class FlipperLcd {
    constructor({ scale = 4, grid = true } = {}) {
        this.scale = scale;
        this.grid = grid && scale >= 3;
        this.pixels = new Uint8Array(1024);
        this.backlight = 255;
        this.dirty = true;

        // hi-res canvas, integer scaled: usable directly as a three.js CanvasTexture
        this.canvas = document.createElement('canvas');
        this.canvas.width = LCD_WIDTH * scale;
        this.canvas.height = LCD_HEIGHT * scale;
        this.ctx = this.canvas.getContext('2d', { alpha: false });
        this.image = this.ctx.createImageData(this.canvas.width, this.canvas.height);
        this.draw();
    }

    setFrame(pixels) {
        this.pixels.set(pixels);
        this.dirty = true;
    }

    setBacklight(value) {
        if (value === this.backlight) return;
        this.backlight = value;
        this.dirty = true;
    }

    palette() {
        const t = this.backlight / 255;
        return {
            bg: mix(DARK.bg, LIT.bg, t),
            ghost: mix(DARK.ghost, LIT.ghost, t),
            gap: mix(DARK.gap, LIT.gap, t),
            ink: mix(DARK.ink, LIT.ink, t),
        };
    }

    // returns true if the canvas changed
    draw() {
        if (!this.dirty) return false;
        this.dirty = false;

        const { scale, grid, pixels } = this;
        const data = this.image.data;
        const width = this.canvas.width;
        const colors = this.palette();

        for (let y = 0; y < LCD_HEIGHT; y++) {
            for (let x = 0; x < LCD_WIDTH; x++) {
                const on = pixelAt(pixels, x, y);
                const fill = on ? colors.ink : colors.ghost;
                for (let sy = 0; sy < scale; sy++) {
                    let offset = ((y * scale + sy) * width + x * scale) * 4;
                    for (let sx = 0; sx < scale; sx++) {
                        const edge = grid && (sx === scale - 1 || sy === scale - 1);
                        const c = edge ? (on ? colors.ink : colors.gap) : fill;
                        data[offset] = c[0];
                        data[offset + 1] = c[1];
                        data[offset + 2] = c[2];
                        data[offset + 3] = 255;
                        offset += 4;
                    }
                }
            }
        }
        this.ctx.putImageData(this.image, 0, 0);
        return true;
    }

    // copy onto a visible canvas at an integer multiple, no smoothing
    blit(target) {
        const ctx = target.getContext('2d', { alpha: false });
        ctx.imageSmoothingEnabled = false;
        ctx.drawImage(this.canvas, 0, 0, target.width, target.height);
    }
}
