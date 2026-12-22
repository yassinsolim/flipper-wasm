// boots the webassembly firmware straight in node (no browser, no worker) and
// drives it the way web/flipper-worker.js does: javascript owns the clock.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

export const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
export const KEYS = { up: 0, down: 1, right: 2, left: 3, ok: 4, back: 5 };

const SPEAKER_LOG_SIZE = 64;

function copyTree(FS, src, dst) {
    FS.mkdirTree(dst);
    for (const entry of fs.readdirSync(src, { withFileTypes: true })) {
        const from = path.join(src, entry.name);
        const to = `${dst}/${entry.name}`;
        if (entry.isDirectory()) copyTree(FS, from, to);
        else FS.writeFile(to, fs.readFileSync(from));
    }
}

export function requireBuild(buildDir = 'build/wasm-release', sdDir = 'build/sd-web') {
    const build = path.resolve(ROOT, buildDir);
    const sd = path.resolve(ROOT, sdDir);
    for (const file of [path.join(build, 'flipper.mjs'), path.join(build, 'flipper.wasm'), sd]) {
        if (!fs.existsSync(file)) throw new Error(`${file} is missing, run "npm run build" first`);
    }
    return { build, sd };
}

export async function bootFlipper({ buildDir, sdDir, stepMs = 16, bootMs = 3000, onLog = null } = {}) {
    const { build, sd } = requireBuild(buildDir, sdDir);
    const { default: createFlipper } = await import(pathToFileURL(path.join(build, 'flipper.mjs')).href);

    let crashed = null;
    const mod = await createFlipper({
        print: (text) => onLog && onLog(text, false),
        printErr: (text) => onLog && onLog(text, true),
        onFlipperCrash: (text, where) => {
            crashed = `${text} @ ${where}`;
        },
        preRun: [(m) => copyTree(m.FS, sd, '/sd')],
    });

    let speakerSeen = 0;
    const flipper = {
        mod,
        get crashed() {
            return crashed;
        },
        // advance virtual time in worker sized steps
        run(ms, step = stepMs) {
            for (let left = ms; left > 0; left -= step) {
                mod._flipper_step(Math.min(step, left));
                if (crashed) throw new Error(`firmware crashed: ${crashed}`);
            }
        },
        press(key, holdMs = 80, afterMs = 120) {
            mod._flipper_input(KEYS[key], 1);
            flipper.run(holdMs);
            mod._flipper_input(KEYS[key], 0);
            flipper.run(afterMs);
        },
        frame() {
            const ptr = mod._flipper_frame();
            const view = new DataView(mod.HEAPU8.buffer);
            return {
                seq: view.getUint32(ptr, true),
                pixels: mod.HEAPU8.slice(ptr + 8, ptr + 8 + 1024),
            };
        },
        // two lcd rows per text row
        ascii() {
            const { pixels } = flipper.frame();
            const at = (x, y) => (pixels[(y >> 3) * 128 + x] >> (y & 7)) & 1;
            const rows = [];
            for (let y = 0; y < 64; y += 2) {
                let row = '';
                for (let x = 0; x < 128; x++) {
                    const top = at(x, y);
                    const bottom = at(x, y + 1);
                    row += top && bottom ? '█' : top ? '▀' : bottom ? '▄' : ' ';
                }
                rows.push(row);
            }
            return rows.join('\n');
        },
        // speaker events logged since the last call
        speakerEvents() {
            const ptr = mod._flipper_speaker_log();
            const view = new DataView(mod.HEAPU8.buffer);
            const count = view.getUint32(ptr, true);
            const events = [];
            for (let i = Math.max(speakerSeen, count - SPEAKER_LOG_SIZE); i < count; i++) {
                const at = ptr + 4 + (i % SPEAKER_LOG_SIZE) * 12;
                events.push({
                    tick: view.getUint32(at, true),
                    frequency: view.getFloat32(at + 4, true),
                    volume: view.getFloat32(at + 8, true),
                });
            }
            speakerSeen = count;
            return events;
        },
    };

    mod._flipper_boot();
    flipper.run(bootMs);
    return flipper;
}
