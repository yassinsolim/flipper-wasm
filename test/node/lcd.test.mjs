// the lcd renderer must produce the same picture as painting pixel by pixel.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { LCD_WIDTH, LCD_HEIGHT, lcdColors, pixelAt, rasterize } from '../../web/demo/flipper-lcd.js';

// the plain definition of the picture, one rgba image pixel at a time: ink for
// a lit lcd pixel; an unlit one shows faintly, with a darker gap on its right
// and bottom edge when the pixel grid is drawn
function reference(pixels, scale, grid, colors) {
    const width = LCD_WIDTH * scale;
    const data = new Uint8ClampedArray(width * LCD_HEIGHT * scale * 4);
    for (let y = 0; y < LCD_HEIGHT * scale; y++) {
        for (let x = 0; x < width; x++) {
            const lit = pixelAt(pixels, Math.floor(x / scale), Math.floor(y / scale));
            const edge = grid && (x % scale === scale - 1 || y % scale === scale - 1);
            const color = lit ? colors.ink : edge ? colors.gap : colors.ghost;
            data.set([color[0], color[1], color[2], 255], (y * width + x) * 4);
        }
    }
    return data;
}

function render(pixels, scale, grid, colors, into = null, firstRow, lastRow) {
    const data = into || new Uint8ClampedArray(LCD_WIDTH * scale * LCD_HEIGHT * scale * 4);
    rasterize(pixels, new Uint32Array(data.buffer), scale, grid, colors, firstRow, lastRow);
    return data;
}

// repeatable noise, so a failure can be reproduced
function noise(seed) {
    const pixels = new Uint8Array(1024);
    let state = seed;
    for (let i = 0; i < pixels.length; i++) {
        state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
        pixels[i] = state >>> 24;
    }
    return pixels;
}

function firstDifference(a, b) {
    if (a.length !== b.length) return 0;
    for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return i;
    return -1;
}

test('every scale, grid setting and backlight level matches the pixel by pixel picture', () => {
    for (const scale of [1, 2, 3, 4, 5, 8, 12]) {
        for (const grid of [false, true]) {
            for (const backlight of [0, 40, 255]) {
                const colors = lcdColors(backlight);
                const pixels = noise(scale * 1000 + backlight + (grid ? 1 : 0));
                const at = firstDifference(render(pixels, scale, grid, colors), reference(pixels, scale, grid, colors));
                assert.equal(at, -1, `scale ${scale} grid ${grid} backlight ${backlight}: differs at byte ${at}`);
            }
        }
    }
});

test('the backlight level changes the picture, and ink stays readable on it', () => {
    const lit = lcdColors(255);
    const dark = lcdColors(0);
    assert.notDeepEqual(lit.ghost, dark.ghost);
    for (const colors of [lit, dark, lcdColors(128)]) {
        assert.notDeepEqual(colors.ink, colors.ghost);
        assert.notDeepEqual(colors.gap, colors.ghost);
    }
});

test('repainting only some rows paints those right and leaves the others alone', () => {
    const scale = 4;
    const colors = lcdColors(255);
    const before = noise(1);
    const after = noise(2);
    const data = render(before, scale, true, colors);
    render(after, scale, true, colors, data, 16, 40);

    const rowBytes = LCD_WIDTH * scale * scale * 4;
    const expected = reference(before, scale, true, colors);
    expected.set(reference(after, scale, true, colors).subarray(16 * rowBytes, 40 * rowBytes), 16 * rowBytes);
    assert.equal(firstDifference(data, expected), -1);
});
