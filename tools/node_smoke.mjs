// boots the webassembly firmware in node, presses buttons and dumps frames.
// exits non-zero when the firmware crashes or never draws.
// usage: node tools/node_smoke.mjs <build-dir> [script]
// script: comma separated keys (up, down, left, right, ok, back), key:holdMs, wait:ms
import { bootFlipper, KEYS } from '../test/helpers/runtime.mjs';

const buildDir = process.argv[2] || 'build/wasm-release';
const script = process.argv[3] || '';
const quiet = Boolean(process.env.QUIET);

try {
    const started = performance.now();
    const flipper = await bootFlipper({
        buildDir,
        onLog: (text, isError) => {
            if (isError) console.log('[fw:err]', text);
            else if (!quiet) console.log('[fw]', text);
        },
    });
    const { mod } = flipper;
    console.log(flipper.ascii());
    console.log(
        `threads=${mod._flipper_thread_count()} switches=${mod._flipper_switch_count()} tick=${mod._flipper_tick()} ` +
            `heap_used=${mod._flipper_heap_used()} wall=${(performance.now() - started).toFixed(0)}ms`,
    );
    if (flipper.frame().seq === 0) throw new Error('the firmware booted but never drew a frame');

    for (const step of script.split(',').filter(Boolean)) {
        const [key, hold] = step.split(':');
        if (key === 'wait') flipper.run(Number(hold || 1000));
        else if (key in KEYS) flipper.press(key, Number(hold || 80));
        else throw new Error(`unknown step "${step}"`);
        console.log(`after ${step}:`);
        console.log(flipper.ascii());
    }
    process.exit(0);
} catch (err) {
    console.error(`smoke test failed: ${err.message}`);
    process.exit(1);
}
