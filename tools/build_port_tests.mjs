// links the objects of a finished build with test/port/port_probe.c, for
// test/node/core-port.test.mjs. compile and link flags are those of the build.
// usage: node tools/build_port_tests.mjs [build-dir]   (emcc and ninja on PATH)
import { execFileSync, execSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const buildDir = path.resolve(process.argv[2] || path.join(root, 'build/wasm-release'));
const probe = path.join(root, 'test/port/port_probe.c');
const outDir = 'port-tests';

function ninja(...args) {
    return execFileSync('ninja', ['-C', buildDir, ...args], { encoding: 'utf8', maxBuffer: 1 << 28 });
}

function replaceOnce(text, from, to) {
    if (text.split(from).length < 2) throw new Error(`not in the build command: ${from}`);
    return text.replaceAll(from, to);
}

ninja('flipper.mjs');
const compdb = ninja('-t', 'compdb');
const unit = JSON.parse(compdb.slice(compdb.indexOf('[')))
    .find((entry) => entry.file.endsWith('port/services/storage_ext_posix.c'));
const link = ninja('-t', 'commands', 'flipper.mjs').trim().split('\n').at(-1);

const object = `${outDir}/port_probe.c.o`;
const compile = replaceOnce(replaceOnce(unit.command, unit.file, probe), unit.output, object);

fs.mkdirSync(path.join(buildDir, outDir), { recursive: true });
execSync(compile, { cwd: buildDir, stdio: 'inherit' });
execSync(replaceOnce(link, '-o flipper.mjs', `${object} -o ${outDir}/flipper.mjs`), { cwd: buildDir, stdio: 'inherit' });
console.log(path.join(buildDir, outDir, 'flipper.mjs'));
