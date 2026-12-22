// draws the flipper's 128x64 framebuffer like the real backlit st7567 lcd.
// the framebuffer is u8g2's tile layout: 8 pages of 128 bytes, bit 0 of each
// byte is the top pixel of that page.

export const LCD_WIDTH = 128;
export const LCD_HEIGHT = 64;
const PAGE_ROWS = 8;

// measured by eye against photos of the device: warm orange backlight, near black ink
const LIT = { bg: [255, 138, 22], ghost: [246, 130, 18], gap: [236, 122, 16], ink: [26, 16, 6] };
const DARK = { bg: [58, 42, 26], ghost: [56, 40, 25], gap: [52, 37, 23], ink: [20, 14, 8] };

function mix(a, b, t) {
    return [0, 1, 2].map((i) => Math.round(a[i] + (b[i] - a[i]) * t));
}

export function pixelAt(pixels, x, y) {
    return (pixels[(y >> 3) * LCD_WIDTH + x] >> (y & 7)) & 1;
}

// rgb of every part of the lcd at a backlight level of 0..255
export function lcdColors(backlight) {
    const t = backlight / 255;
    return {
        bg: mix(DARK.bg, LIT.bg, t),
        ghost: mix(DARK.ghost, LIT.ghost, t),
        gap: mix(DARK.gap, LIT.gap, t),
        ink: mix(DARK.ink, LIT.ink, t),
    };
}

// one opaque rgba pixel as the 32 bit word that has those bytes on this machine
const packBytes = new Uint8ClampedArray(4);
const packWord = new Uint32Array(packBytes.buffer);
function pack(color) {
    packBytes[0] = color[0];
    packBytes[1] = color[1];
    packBytes[2] = color[2];
    packBytes[3] = 255;
    return packWord[0];
}

// paints lcd rows [firstRow, lastRow) into out, a Uint32Array over the rgba
// bytes of a (128 * scale) wide image. every lcd pixel becomes a scale x scale
// cell; with a grid its right column and bottom row show the gap between pixels.
export function rasterize(pixels, out, scale, grid, colors, firstRow = 0, lastRow = LCD_HEIGHT) {
    const ink = pack(colors.ink);
    const ghost = pack(colors.ghost);
    const gap = pack(colors.gap);
    const width = LCD_WIDTH * scale;
    const body = grid ? scale - 1 : scale;

    for (let y = firstRow; y < lastRow; y++) {
        const page = (y >> 3) * LCD_WIDTH;
        const bit = y & 7;
        const top = y * scale * width;

        // the first image row of this lcd row, word by word
        let o = top;
        for (let x = 0; x < LCD_WIDTH; x++) {
            const on = (pixels[page + x] >> bit) & 1;
            const fill = on ? ink : ghost;
            for (let s = 0; s < body; s++) out[o++] = fill;
            if (grid) out[o++] = on ? ink : gap;
        }
        // the rows below it are the same
        for (let s = 1; s < body; s++) out.copyWithin(top + s * width, top, top + width);
        if (!grid) continue;

        // and the gap row closes the cell
        o = top + body * width;
        for (let x = 0; x < LCD_WIDTH; x++) {
            const edge = (pixels[page + x] >> bit) & 1 ? ink : gap;
            for (let s = 0; s < scale; s++) out[o++] = edge;
        }
    }
}

export class FlipperLcd {
    constructor({ scale = 4, grid = true } = {}) {
        this.wantGrid = grid;
        this.pixels = new Uint8Array(1024);
        this.backlight = 255;
        // what the canvas shows, to repaint only the pages that changed
        this.shown = new Uint8Array(1024);

        // hi-res canvas, integer scaled: usable directly as a three.js CanvasTexture
        this.canvas = document.createElement('canvas');
        this.ctx = this.canvas.getContext('2d', { alpha: false });
        this.scale = 0;
        this.setScale(scale);
    }

    // image pixels per lcd pixel. changing it resizes the canvas, so a page can
    // keep lcd pixels on whole screen pixels when its layout changes.
    setScale(scale) {
        if (scale === this.scale) return;
        this.scale = scale;
        this.grid = this.wantGrid && scale >= 3;
        this.canvas.width = LCD_WIDTH * scale;
        this.canvas.height = LCD_HEIGHT * scale;
        this.image = this.ctx.createImageData(this.canvas.width, this.canvas.height);
        this.words = new Uint32Array(this.image.data.buffer);
        this.dirty = true;
        this.repaint = true;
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
        this.repaint = true;
    }

    palette() {
        return lcdColors(this.backlight);
    }

    // returns true if the canvas changed
    draw() {
        if (!this.dirty) return false;
        this.dirty = false;

        const { scale, pixels, shown } = this;
        let first = LCD_HEIGHT;
        let last = 0;
        if (this.repaint) {
            this.repaint = false;
            first = 0;
            last = LCD_HEIGHT;
        } else {
            for (let page = 0; page < LCD_HEIGHT / PAGE_ROWS; page++) {
                const end = (page + 1) * LCD_WIDTH;
                let i = page * LCD_WIDTH;
                while (i < end && pixels[i] === shown[i]) i++;
                if (i === end) continue;
                first = Math.min(first, page * PAGE_ROWS);
                last = (page + 1) * PAGE_ROWS;
            }
            if (first >= last) return false;
        }

        shown.set(pixels);
        rasterize(pixels, this.words, scale, this.grid, this.palette(), first, last);
        this.ctx.putImageData(this.image, 0, 0, 0, first * scale, this.canvas.width, (last - first) * scale);
        return true;
    }

    // copy onto a visible canvas at an integer multiple, no smoothing
    blit(target) {
        const ctx = target.getContext('2d', { alpha: false });
        ctx.imageSmoothingEnabled = false;
        ctx.drawImage(this.canvas, 0, 0, target.width, target.height);
    }
}
