// the port layer against what the device's hal and fatfs do: sd card storage, rtc
// alarm, factory reset, gpio interrupts, run time counter.
// needs the probe build: node tools/build_port_tests.mjs
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { test } from 'node:test';
import { fileURLToPath, pathToFileURL } from 'node:url';

process.env.TZ = 'UTC';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const modulePath = path.resolve(process.env.PORT_TESTS_MODULE || path.join(root, 'build/wasm-release/port-tests/flipper.mjs'));
const built = fs.existsSync(modulePath);
const options = { skip: built ? false : 'run node tools/build_port_tests.mjs first' };
const createFlipper = built ? (await import(pathToFileURL(modulePath).href)).default : null;

// keep in sync with ProbeOp in test/port/port_probe.c
const OPS = ['open', 'close', 'read', 'write', 'seek', 'tell', 'size', 'truncate',
    'dirOpen', 'dirClose', 'stat', 'mkdir', 'remove', 'usedBytes'];
const ERRORS = ['OK', 'NOT_READY', 'EXIST', 'NOT_EXIST', 'INVALID_PARAMETER', 'DENIED',
    'INVALID_NAME', 'INTERNAL', 'NOT_IMPLEMENTED', 'ALREADY_OPEN'];
const READ = 1;
const WRITE = 2;
const OPEN_EXISTING = 1;
const CREATE_ALWAYS = 16;

async function boot({ files = {}, backup = null } = {}) {
    let crash = null;
    const mod = await createFlipper({
        print: () => {},
        printErr: () => {},
        onFlipperCrash: (text, where) => { crash = `${text} (${where})`; },
        preRun: [(m) => {
            m.FS.mkdirTree('/sd');
            for (const [name, data] of Object.entries(files)) {
                m.FS.mkdirTree(path.posix.dirname(name));
                m.FS.writeFile(name, data);
            }
        }],
    });
    if (backup) {
        const ptr = mod._malloc(backup.length);
        mod.HEAPU8.set(backup, ptr);
        assert.ok(mod._flipper_rtc_restore(ptr, backup.length), 'backup refused');
        mod._free(ptr);
    }
    const step = (ms) => {
        for (let t = 0; t < ms; t += 10) {
            mod._flipper_step(10);
            assert.equal(crash, null, 'the firmware crashed');
        }
    };
    mod._flipper_boot();
    step(2000);

    const storage = {};
    for (const [index, op] of OPS.entries()) {
        storage[op] = (name = '', a = 0, b = 0) => {
            const ptr = mod.stringToNewUTF8(name);
            mod._probe_storage_start(index, ptr, a, b);
            mod._free(ptr);
            for (let waited = 0; !mod._probe_storage_done(); waited += 10) {
                assert.ok(waited < 5000, `storage ${op} never returned`);
                step(10);
            }
            return { value: mod._probe_storage_value(), error: ERRORS[mod._probe_storage_error()] };
        };
    }
    return {
        mod,
        FS: mod.FS,
        step,
        storage,
        exists: (name) => mod.FS.analyzePath(name).exists,
        backup: () => {
            const ptr = mod._flipper_rtc_save();
            return mod.HEAPU8.slice(ptr, ptr + mod._flipper_rtc_size());
        },
    };
}

// the browser clock, moved by hand. returns a function that sets the time
function mockClock(t, start) {
    const real = Date.now;
    let now = Date.parse(start);
    Date.now = () => now;
    t.after(() => { Date.now = real; });
    return (time) => { now = Date.parse(time); };
}

test('paths cannot leave the sd card', options, async () => {
    const { FS, exists, storage } = await boot({ files: { '/outside/secret.txt': 'secret' } });
    assert.equal(storage.open('/ext/../outside/secret.txt', READ, OPEN_EXISTING).error, 'INVALID_NAME');
    storage.close();
    assert.equal(storage.open('/ext/../outside/new.txt', WRITE, CREATE_ALWAYS).error, 'INVALID_NAME');
    storage.close();
    assert.equal(storage.stat('/ext/../outside/secret.txt').error, 'INVALID_NAME');
    assert.equal(storage.dirOpen('/ext/..').error, 'INVALID_NAME');
    storage.dirClose();
    assert.equal(storage.mkdir('/ext/../outside/dir').error, 'INVALID_NAME');
    assert.equal(storage.remove('/ext/../outside/secret.txt').error, 'INVALID_NAME');
    assert.deepEqual(FS.readdir('/outside').sort(), ['.', '..', 'secret.txt']);
    assert.ok(exists('/sd'));
});

test('names fatfs refuses are refused, ordinary dots are not', options, async () => {
    const { storage } = await boot();
    for (const name of ['a:b', 'what?', 'x*', 'a|b', '"q"', 'n'.repeat(256)]) {
        assert.equal(storage.mkdir(`/ext/${name}`).error, 'INVALID_NAME', name);
    }
    for (const name of ['.hidden', 'a..b', 'v1.2 final', 'n'.repeat(255)]) {
        assert.equal(storage.mkdir(`/ext/${name}`).error, 'OK', name);
    }
});

test('a path that is too long never touches another file', options, async () => {
    // fills the port's 512 byte path buffer exactly: one more character used to be cut off
    const directory = `/sd/${'d'.repeat(200)}/${'e'.repeat(200)}/`;
    const victim = directory + 'v'.repeat(511 - directory.length);
    const { exists, storage } = await boot({ files: { [victim]: 'keep me' } });
    const name = victim.replace('/sd', '/ext');
    assert.equal(storage.stat(name).error, 'OK');
    assert.equal(storage.remove(`${name}x`).error, 'INVALID_NAME');
    assert.ok(exists(victim), 'removing a longer path removed this file');
});

test('the root of the card cannot be removed', options, async () => {
    const { FS, exists, storage } = await boot();
    for (const name of FS.readdir('/sd')) {
        if (name !== '.' && name !== '..') FS.rename(`/sd/${name}`, `/${name}`);
    }
    assert.equal(storage.remove('/ext/').error, 'INVALID_NAME');
    assert.ok(exists('/sd'));
});

test('file access rights and directories give the errors of fatfs', options, async () => {
    const { FS, storage } = await boot({ files: { '/sd/dir/file.bin': new Uint8Array(100) } });
    assert.equal(storage.open('/ext/dir/file.bin', READ, OPEN_EXISTING).error, 'OK');
    assert.deepEqual(storage.write('', 10), { value: 0, error: 'DENIED' });
    assert.deepEqual(storage.truncate(), { value: 0, error: 'DENIED' });
    storage.close();
    assert.equal(FS.stat('/sd/dir/file.bin').size, 100);

    assert.equal(storage.open('/ext/dir/file.bin', WRITE, OPEN_EXISTING).error, 'OK');
    assert.deepEqual(storage.read('', 10), { value: 0, error: 'DENIED' });
    storage.close();

    assert.equal(storage.open('/ext/dir', WRITE, CREATE_ALWAYS).error, 'DENIED');
    storage.close();
    assert.equal(storage.open('/ext/dir', READ, OPEN_EXISTING).error, 'NOT_EXIST');
    storage.close();
});

test('seeking in a read-only file stops at its end', options, async () => {
    const { storage } = await boot({ files: { '/sd/file.bin': new Uint8Array(100) } });
    storage.open('/ext/file.bin', READ, OPEN_EXISTING);
    storage.seek('', 60, 1);
    assert.equal(storage.tell().value, 60);
    storage.seek('', 1000, 0);
    assert.equal(storage.tell().value, 100);
    storage.seek('', 1000, 1);
    assert.equal(storage.tell().value, 100);
    storage.close();
});

test('free space is right for a deep directory tree', options, async () => {
    const { FS, storage } = await boot();
    const before = storage.usedBytes('/ext').value;
    let directory = '/sd';
    for (let depth = 0; depth < 300; depth++) {
        directory += '/dd';
        FS.mkdir(directory);
        FS.writeFile(`${directory}/f`, new Uint8Array(10));
    }
    assert.deepEqual(storage.usedBytes('/ext'), { value: before + 3000, error: 'OK' });
});

test('the alarm rings at its second, every day', options, async (t) => {
    const setClock = mockClock(t, '2026-03-01T07:59:30Z');
    const { mod, step } = await boot();
    mod._probe_alarm_watch();
    mod._probe_alarm_set(8, 0, 20);
    const ringsAt = (time) => {
        setClock(time);
        step(1000);
        return mod._probe_alarm_fired();
    };
    assert.equal(ringsAt('2026-03-01T08:00:19Z'), 0, 'too early');
    assert.equal(ringsAt('2026-03-01T08:00:20Z'), 1);
    assert.equal(ringsAt('2026-03-01T08:00:45Z'), 1, 'rang twice');
    assert.equal(ringsAt('2026-03-01T20:00:00Z'), 1);
    assert.equal(ringsAt('2026-03-02T08:00:19Z'), 1);
    assert.equal(ringsAt('2026-03-02T08:00:21Z'), 2, 'silent on the second day');
});

test('an alarm set for a moment that just passed waits for tomorrow', options, async (t) => {
    const setClock = mockClock(t, '2026-03-01T08:00:30Z');
    const { mod, step } = await boot();
    mod._probe_alarm_watch();
    mod._probe_alarm_set(8, 0, 0);
    step(1000);
    assert.equal(mod._probe_alarm_fired(), 0);
    setClock('2026-03-02T08:00:00Z');
    step(1000);
    assert.equal(mod._probe_alarm_fired(), 1);
});

test('the alarm survives a reload', options, async () => {
    const first = await boot();
    const seq = first.mod._flipper_rtc_seq();
    first.mod._probe_alarm_set(6, 45, 0);
    assert.notEqual(first.mod._flipper_rtc_seq(), seq, 'the page would not save it');
    const second = await boot({ backup: first.backup() });
    assert.equal(second.mod._probe_alarm_get(), (6 * 60 + 45) * 60);
});

test('a backup saved before the alarm was kept still loads', options, async () => {
    const first = await boot();
    first.mod._probe_set_imperial();
    first.mod._probe_alarm_set(6, 45, 0);
    const backup = first.backup();
    backup.fill(0, 19, 24);
    const second = await boot({ backup });
    assert.equal(second.mod._probe_is_imperial(), 1);
    assert.equal(second.mod._probe_alarm_get(), -1);
});

test('a factory reset erases internal storage and settings once', options, async () => {
    const files = {
        '/sd/.int/.old.settings': 'old',
        '/sd/.int/nested/deeper/file': 'old',
        '/sd/apps_data/app/file': 'keep',
        '/sd/readme.txt': 'keep',
    };
    const first = await boot({ files });
    first.mod._probe_set_imperial();
    first.mod._probe_factory_reset();

    const second = await boot({ files, backup: first.backup() });
    assert.equal(second.mod._probe_is_imperial(), 0);
    assert.ok(!second.exists('/sd/.int/.old.settings'));
    assert.ok(!second.exists('/sd/.int/nested'));
    assert.ok(second.exists('/sd/apps_data/app/file'));
    assert.ok(second.exists('/sd/readme.txt'));

    const third = await boot({ files, backup: second.backup() });
    assert.ok(third.exists('/sd/.int/.old.settings'), 'erased again on the next boot');
});

test('a disabled gpio interrupt stays quiet until it is enabled again', options, async () => {
    const { mod } = await boot();
    assert.equal(mod._probe_gpio_interrupts(), 101);
});

test('the run time counter keeps counting after 71 minutes', options, async (t) => {
    const { mod } = await boot();
    let now = 2 * 60 * 60 * 1000;
    performance.now = () => now;
    t.after(() => { delete performance.now; });
    const before = mod._probe_run_time() >>> 0;
    now += 1000;
    assert.equal(((mod._probe_run_time() >>> 0) - before) >>> 0, 1_000_000);
});
