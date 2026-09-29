// boots the webassembly firmware in node, presses buttons and dumps frames.
// usage: node tools/node_smoke.mjs <build-dir> [script]
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

const buildDir = path.resolve(process.argv[2] || 'build/wasm-debug');
const sdSource = path.resolve('build/sd');
const script = process.argv[3] || '';

const { default: createFlipper } = await import(pathToFileURL(path.join(buildDir, 'flipper.mjs')).href);

function copyTree(FS, src, dst) {
    FS.mkdirTree(dst);
    for (const entry of fs.readdirSync(src, { withFileTypes: true })) {
        const s = path.join(src, entry.name);
        const d = `${dst}/${entry.name}`;
        if (entry.isDirectory()) copyTree(FS, s, d);
        else FS.writeFile(d, fs.readFileSync(s));
    }
}

let crashed = null;
const logs = [];
const mod = await createFlipper({
    print: (t) => { logs.push(t); if (!process.env.QUIET) console.log('[fw]', t); },
    printErr: (t) => console.log('[fw:err]', t),
    onFlipperCrash: (text, where) => { crashed = `${text} @ ${where}`; },
    preRun: [(m) => { copyTree(m.FS, sdSource, '/sd'); }],
});

const KEYS = { up: 0, down: 1, right: 2, left: 3, ok: 4, back: 5 };

function frame() {
    const ptr = mod._flipper_frame();
    const seq = mod.HEAPU32[ptr >> 2];
    const buf = mod.HEAPU8.subarray(ptr + 8, ptr + 8 + 1024);
    return { seq, buf };
}

function ascii() {
    const { buf, seq } = frame();
    const rows = [];
    for (let y = 0; y < 64; y += 2) {
        let row = '';
        for (let x = 0; x < 128; x++) {
            const a = (buf[(y >> 3) * 128 + x] >> (y & 7)) & 1;
            const b = (buf[((y + 1) >> 3) * 128 + x] >> ((y + 1) & 7)) & 1;
            row += a && b ? '█' : a ? '▀' : b ? '▄' : ' ';
        }
        rows.push(row);
    }
    return `frame #${seq}\n` + rows.join('\n');
}

let wallTime = 0;
function run(ms) {
    for (let t = 0; t < ms; t += 16) {
        mod._flipper_step(16);
        wallTime += 16;
        if (crashed) throw new Error('firmware crashed: ' + crashed);
    }
}

function press(key, holdMs = 80) {
    mod._flipper_input(KEYS[key], 1);
    run(holdMs);
    mod._flipper_input(KEYS[key], 0);
    run(120);
}

const t0 = performance.now();
mod._flipper_boot();
run(3000);
console.log(ascii());
console.log(`threads=${mod._flipper_thread_count()} switches=${mod._flipper_switch_count()} tick=${mod._flipper_tick()} wall=${(performance.now() - t0).toFixed(0)}ms`);

for (const step of script.split(',').filter(Boolean)) {
    const [key, hold] = step.split(':');
    if (key === 'wait') { run(Number(hold || 1000)); }
    else press(key, Number(hold || 80));
    console.log(`after ${step}:`);
    console.log(ascii());
}
if (crashed) console.log('CRASH', crashed);
process.exit(0);
