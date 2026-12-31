// runs the webassembly flipper firmware in a dedicated worker.
// the page talks to it only through postMessage, which keeps the gpl firmware
// a separate program from whatever site embeds it.
// gpl-3.0-or-later (part of flipper-wasm).

const STEP_INTERVAL_MS = 16;
// the input service debounces a pin for 4 ticks: after a button change step
// again this soon instead of a whole interval later, so the lcd answers faster
const INPUT_SETTLE_MS = 5;
const PERSIST_INTERVAL_MS = 2000;
// what the firmware writes that is worth keeping: settings, dolphin state, app data
const PERSIST_ROOTS = ['/sd/.int', '/sd/apps_data'];
const MAX_CATCHUP_MS = 100;
// a browser that never answers the indexeddb open must not keep the device from booting
const STORE_LOAD_TIMEOUT_MS = 3000;
// layout of port/target/wasm_hw_state.h
const SPEAKER_LOG_SIZE = 64;
const SPEAKER_EVENT_BYTES = 12;

let mod = null;
let running = false;
let timer = 0;
let lastTime = 0;
let carry = 0;
let lastFrameSeq = -1;
let lastLightSeq = -1;
let speakerSeen = 0;
let crashed = false;
let busyMs = 0;
let statsFrom = 0;
let store = null;
let storeBroken = false;
let persistTimer = 0;
let persistChain = Promise.resolve();
const persisted = new Map();
// the rtc backup registers live next to the sd files under a key that isn't a path
const RTC_KEY = 'rtc:backup';
let rtcSeq = -1;

self.onmessage = (event) => {
    const msg = event.data;
    switch (msg.type) {
        case 'init':
            init(msg).catch((err) => post({ type: 'error', text: String(err && err.stack || err) }));
            break;
        case 'input':
            if (!mod || crashed) break;
            // bring virtual time up to this moment first, so a hold lasts as
            // long for the firmware as it did for the finger
            if (running && !advance()) break;
            mod._flipper_input(msg.key, msg.pressed ? 1 : 0);
            if (running) schedule(INPUT_SETTLE_MS);
            break;
        case 'pause':
            pause();
            break;
        case 'resume':
            resume();
            break;
        case 'battery':
            if (mod) mod._flipper_set_battery(msg.percent, msg.usb ? 1 : 0);
            break;
        case 'awake':
            if (mod && !crashed) mod._flipper_set_awake(msg.awake ? 1 : 0);
            break;
        case 'wake':
            if (mod && !crashed) mod._flipper_wake();
            break;
        case 'flush':
            // answered once the data is really in indexeddb, the page waits for
            // this before it ends the worker
            persistNow().then(() => post({ type: 'flushed', id: msg.id }));
            break;
        case 'reset-storage':
            resetStorage().then(() => post({ type: 'storage-cleared', id: msg.id }));
            break;
    }
};

function post(msg, transfer) {
    self.postMessage(msg, transfer || []);
}

async function fetchSd(sdUrl) {
    const response = await fetch(sdUrl);
    if (!response.ok) throw new Error(`sd image: http ${response.status}`);
    // the sd image is a gzipped tar, unpacked here so any static host works
    if (sdUrl.split('?')[0].endsWith('.tar')) return response.arrayBuffer();
    if (typeof DecompressionStream !== 'function') {
        throw new Error('this browser cannot unpack the sd image (DecompressionStream is missing)');
    }
    return new Response(response.body.pipeThrough(new DecompressionStream('gzip'))).arrayBuffer();
}

// what was saved earlier, or nothing when the browser has no usable indexeddb
// (private windows, blocked site data): the device still runs, it just forgets.
// forget: throw the saved files away first, for a boot like the very first one.
async function loadSaved(forget) {
    let timeout = 0;
    try {
        return await Promise.race([
            forget ? store.clear().then(() => new Map()) : store.load(),
            new Promise((resolve, reject) => {
                timeout = setTimeout(() => reject(new Error('indexeddb did not answer')), STORE_LOAD_TIMEOUT_MS);
            }),
        ]);
    } catch (err) {
        storageFailed(err);
        return new Map();
    } finally {
        clearTimeout(timeout);
    }
}

function storageFailed(err) {
    if (storeBroken) return;
    storeBroken = true;
    post({ type: 'storage', available: false, text: String(err && err.message || err) });
}

async function init({ moduleUrl, wasmUrl, sdUrl, name, storageKey, resetStorage: forget }) {
    store = new SdStore(storageKey || 'ofw');
    const [{ default: createFlipper }, sd, saved] = await Promise.all([
        import(moduleUrl),
        fetchSd(sdUrl),
        loadSaved(forget),
    ]);

    mod = await createFlipper({
        locateFile: (file) => (file.endsWith('.wasm') ? wasmUrl : file),
        print: (text) => post({ type: 'log', text }),
        printErr: (text) => post({ type: 'log', text, error: true }),
        onFlipperCrash: (text, where, halt) => {
            crashed = true;
            post({ type: 'crash', text, where, halt });
        },
        onFlipperAction: (kind, action) => post({ type: 'action', kind, action }),
        onFlipperPower: (what) => post({ type: 'power', what }),
        preRun: [
            (m) => {
                untar(m.FS, new Uint8Array(sd), '/sd');
                restore(m.FS, saved);
            },
        ],
    });

    if (name) {
        const ptr = mod.stringToNewUTF8(name);
        mod._flipper_set_name(ptr);
        mod._free(ptr);
    }

    restoreRtc(saved.get(RTC_KEY));
    mod._flipper_boot();
    post({ type: 'ready' });
    resume();
    persistTimer = setInterval(persistNow, PERSIST_INTERVAL_MS);
}

function resume() {
    if (!mod || running || crashed) return;
    running = true;
    lastTime = performance.now();
    carry = 0;
    statsFrom = 0;
    busyMs = 0;
    tick();
}

function pause() {
    running = false;
    clearTimeout(timer);
    persistNow();
}

function schedule(ms) {
    clearTimeout(timer);
    timer = setTimeout(tick, ms);
}

// run the firmware up to the present. false when it crashed.
function advance() {
    const now = performance.now();
    // virtual time only moves while running, so a paused device just freezes
    carry += Math.min(now - lastTime, MAX_CATCHUP_MS);
    lastTime = now;
    const ms = Math.floor(carry);
    if (ms <= 0) return true;
    carry -= ms;

    try {
        mod._flipper_step(ms);
    } catch (err) {
        stopped(err);
        return false;
    }
    busyMs += performance.now() - now;
    // the firmware is now at wall time (now - carry)
    publish(now - carry);
    return true;
}

// the firmware threw (furi_crash, furi_halt after power off, or a trap)
function stopped(err) {
    running = false;
    clearTimeout(timer);
    if (!crashed) post({ type: 'crash', text: String(err && err.message || err), where: 'runtime' });
    crashed = true;
    // keep what it wrote before it stopped, then leave the files alone
    clearInterval(persistTimer);
    persistNow();
}

function tick() {
    if (!running || !advance()) return;
    const now = lastTime;
    // share of wall time spent running the firmware, every 2 s
    if (!statsFrom) {
        statsFrom = now;
        busyMs = 0;
    } else if (now - statsFrom >= 2000) {
        post({
            type: 'stats',
            busy: busyMs / (now - statsFrom),
            tick: mod._flipper_tick(),
            heapUsed: mod._flipper_heap_used(),
            threads: mod._flipper_thread_count(),
        });
        statsFrom = now;
        busyMs = 0;
    }
    schedule(STEP_INTERVAL_MS);
}

// stepEnd: the wall time (performance.now clock) the firmware has reached
function publish(stepEnd) {
    const heap = mod.HEAPU8;
    const framePtr = mod._flipper_frame();
    const view = new DataView(heap.buffer);
    const seq = view.getUint32(framePtr, true);
    if (seq !== lastFrameSeq) {
        lastFrameSeq = seq;
        const orientation = view.getUint32(framePtr + 4, true);
        const pixels = heap.slice(framePtr + 8, framePtr + 8 + 1024);
        post({ type: 'frame', seq, orientation, pixels }, [pixels.buffer]);
    }

    // layout matches port/target/wasm_hw_state.h
    const hw = mod._flipper_hw_state();
    const lightSeq = view.getUint32(hw, true);
    if (lightSeq !== lastLightSeq) {
        lastLightSeq = lightSeq;
        post({
            type: 'hw',
            red: heap[hw + 4],
            green: heap[hw + 5],
            blue: heap[hw + 6],
            backlight: heap[hw + 7],
            blinkActive: heap[hw + 8] === 1,
            blinkLight: heap[hw + 9],
            blinkBrightness: heap[hw + 10],
            vibro: heap[hw + 11] === 1,
            blinkOnMs: view.getUint16(hw + 12, true),
            blinkPeriodMs: view.getUint16(hw + 14, true),
        });
    }

    // every speaker change of this step with the moment it happened, so short
    // notes are not lost and note lengths do not depend on the step size
    const log = mod._flipper_speaker_log();
    const count = view.getUint32(log, true);
    if (count !== speakerSeen) {
        const tickNow = mod._flipper_tick();
        const epoch = performance.timeOrigin + stepEnd;
        for (let i = Math.max(speakerSeen, count - SPEAKER_LOG_SIZE); i < count; i++) {
            const at = log + 4 + (i % SPEAKER_LOG_SIZE) * SPEAKER_EVENT_BYTES;
            post({
                type: 'speaker',
                frequency: view.getFloat32(at + 4, true),
                volume: view.getFloat32(at + 8, true),
                // same clock as performance.timeOrigin + performance.now() on the page
                time: epoch - (tickNow - view.getUint32(at, true)),
            });
        }
        speakerSeen = count;
    }
}

// minimal ustar reader for the sd card image
function untar(FS, bytes, root) {
    const decoder = new TextDecoder();
    const text = (start, length) => {
        let end = start;
        while (end < start + length && bytes[end] !== 0) end++;
        return decoder.decode(bytes.subarray(start, end));
    };
    FS.mkdirTree(root);
    let offset = 0;
    while (offset + 512 <= bytes.length) {
        if (bytes[offset] === 0) break;
        const name = text(offset, 100);
        const size = parseInt(text(offset + 124, 12).trim() || '0', 8);
        const type = String.fromCharCode(bytes[offset + 156] || 48);
        const prefix = text(offset + 345, 155);
        offset += 512;
        const rel = ((prefix ? prefix + '/' : '') + name).replace(/^\.\//, '').replace(/\/$/, '');
        if (rel && rel !== '.' && !rel.split('/').some((part) => part.startsWith('._'))) {
            const full = `${root}/${rel}`;
            if (type === '5') {
                FS.mkdirTree(full);
            } else if (type === '0') {
                FS.mkdirTree(full.slice(0, full.lastIndexOf('/')));
                FS.writeFile(full, bytes.subarray(offset, offset + size));
            }
        }
        offset += Math.ceil(size / 512) * 512;
    }
}

// settings and dolphin progress survive reloads through indexeddb
class SdStore {
    constructor(key) {
        this.name = `flipper-wasm-${key}`;
        this.db = null;
    }

    open() {
        if (this.db) return Promise.resolve(this.db);
        return new Promise((resolve, reject) => {
            const req = indexedDB.open(this.name, 1);
            req.onupgradeneeded = () => req.result.createObjectStore('files');
            req.onsuccess = () => resolve((this.db = req.result));
            req.onerror = () => reject(req.error);
            req.onblocked = () => reject(new Error('indexeddb is blocked by another tab'));
        });
    }

    async load() {
        const db = await this.open();
        return new Promise((resolve, reject) => {
            const files = new Map();
            const req = db.transaction('files').objectStore('files').openCursor();
            req.onsuccess = () => {
                const cursor = req.result;
                if (!cursor) return resolve(files);
                files.set(cursor.key, new Uint8Array(cursor.value));
                cursor.continue();
            };
            req.onerror = () => reject(req.error);
        });
    }

    // one transaction: a full disk aborts it as a whole and nothing is half written
    async transact(work) {
        const db = await this.open();
        return new Promise((resolve, reject) => {
            const tx = db.transaction('files', 'readwrite');
            work(tx.objectStore('files'));
            tx.oncomplete = () => resolve();
            tx.onerror = () => reject(tx.error);
            tx.onabort = () => reject(tx.error || new Error('indexeddb transaction aborted'));
        });
    }

    write(puts, deletes) {
        return this.transact((files) => {
            for (const [path, data] of puts) files.put(data, path);
            for (const path of deletes) files.delete(path);
        });
    }

    clear() {
        return this.transact((files) => files.clear());
    }
}

function restore(FS, saved) {
    for (const [path, data] of saved) {
        if (!path.startsWith('/')) continue;
        FS.mkdirTree(path.slice(0, path.lastIndexOf('/')));
        FS.writeFile(path, data);
        persisted.set(path, signature(data));
    }
}

function signature(data) {
    let hash = 2166136261;
    for (let i = 0; i < data.length; i++) hash = Math.imul(hash ^ data[i], 16777619);
    return `${data.length}:${hash >>> 0}`;
}

function walk(FS, dir, out) {
    let names;
    try {
        names = FS.readdir(dir);
    } catch {
        return;
    }
    for (const name of names) {
        if (name === '.' || name === '..') continue;
        const path = `${dir}/${name}`;
        const stat = FS.stat(path);
        if (FS.isDir(stat.mode)) walk(FS, path, out);
        else out.push(path);
    }
}

function restoreRtc(data) {
    if (!data || data.length !== mod._flipper_rtc_size()) return;
    const ptr = mod._malloc(data.length);
    mod.HEAPU8.set(data, ptr);
    mod._flipper_rtc_restore(ptr, data.length);
    mod._free(ptr);
    rtcSeq = mod._flipper_rtc_seq();
}

// writes what changed since the last save. saves run one after the other and
// the returned promise settles when this one is in indexeddb (or has failed).
function persistNow() {
    persistChain = persistChain.then(persistChanges);
    return persistChain;
}

async function persistChanges() {
    if (!mod || !store) return;
    const puts = [];
    const signatures = new Map();
    const seq = mod._flipper_rtc_seq();
    if (seq !== rtcSeq) {
        const ptr = mod._flipper_rtc_save();
        puts.push([RTC_KEY, mod.HEAPU8.slice(ptr, ptr + mod._flipper_rtc_size())]);
    }
    const files = [];
    for (const root of PERSIST_ROOTS) walk(mod.FS, root, files);
    const seen = new Set();
    for (const path of files) {
        seen.add(path);
        const data = mod.FS.readFile(path);
        const sig = signature(data);
        if (persisted.get(path) !== sig) {
            signatures.set(path, sig);
            puts.push([path, data.slice()]);
        }
    }
    const deletes = [...persisted.keys()].filter((path) => !seen.has(path));
    if (!puts.length && !deletes.length) return;

    try {
        await store.write(puts, deletes);
    } catch (err) {
        // nothing is marked as saved, so the next round tries the same files again
        storageFailed(err);
        return;
    }
    rtcSeq = seq;
    for (const [path, sig] of signatures) persisted.set(path, sig);
    for (const path of deletes) persisted.delete(path);
    if (storeBroken) {
        storeBroken = false;
        post({ type: 'storage', available: true });
    }
}

// forget everything that was saved. this instance stops saving, otherwise its
// next round would put the files straight back: the page reboots the device.
function resetStorage() {
    clearInterval(persistTimer);
    const target = store;
    store = null;
    persisted.clear();
    persistChain = persistChain.then(() => target && target.clear()).catch((err) => storageFailed(err));
    return persistChain;
}
