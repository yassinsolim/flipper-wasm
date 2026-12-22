// serves the demo page for the browser tests: the page and worker straight from
// the source tree, the firmware from the build, the sd image packed on the fly.
// requests can be made to fail, to test how the page recovers.
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import zlib from 'node:zlib';
import { ROOT } from './runtime.mjs';

const TYPES = {
    '.html': 'text/html; charset=utf-8',
    '.css': 'text/css; charset=utf-8',
    '.js': 'text/javascript; charset=utf-8',
    '.mjs': 'text/javascript; charset=utf-8',
    '.wasm': 'application/wasm',
    '.md': 'text/markdown; charset=utf-8',
    '.img': 'application/octet-stream',
};

// the worker with an indexeddb that refuses to open, like a browser that blocks site data
const NO_STORAGE = `Object.defineProperty(self, 'indexedDB', { get() { throw new DOMException('blocked for the test', 'SecurityError'); } });\n`;

export async function startServer({ buildDir = path.join(ROOT, 'build/wasm-release') } = {}) {
    const roots = [path.join(ROOT, 'web/demo'), path.join(ROOT, 'web'), buildDir];
    const sdImage = zlib.gzipSync(fs.readFileSync(path.join(ROOT, 'build/sd-web.tar')));
    const failing = new Map();
    const state = { storageBlocked: false };

    const server = http.createServer((request, response) => {
        const route = decodeURIComponent(new URL(request.url, 'http://localhost').pathname);
        const send = (status, type, body) => {
            response.writeHead(status, { 'Content-Type': type, 'Cache-Control': 'no-store' });
            response.end(body);
        };
        if (failing.has(route)) return send(failing.get(route), 'text/plain', 'failed for the test');
        if (route === '/sd.img') return send(200, TYPES['.img'], sdImage);

        const name = route === '/' ? 'index.html' : route.slice(1);
        if (name.includes('..')) return send(400, 'text/plain', 'bad path');
        for (const root of roots) {
            const file = path.join(root, name);
            if (!fs.existsSync(file) || !fs.statSync(file).isFile()) continue;
            let body = fs.readFileSync(file);
            if (name === 'flipper-worker.js' && state.storageBlocked) {
                body = Buffer.concat([Buffer.from(NO_STORAGE), body]);
            }
            return send(200, TYPES[path.extname(file)] || 'application/octet-stream', body);
        }
        send(404, 'text/plain', 'not found');
    });

    await new Promise((resolve, reject) => {
        server.once('error', reject);
        server.listen(0, '127.0.0.1', resolve);
    });

    return {
        url: `http://127.0.0.1:${server.address().port}/`,
        // answer this path with an http error until restore()
        fail: (route, status = 404) => failing.set(route, status),
        blockStorage: (blocked = true) => {
            state.storageBlocked = blocked;
        },
        restore: () => {
            failing.clear();
            state.storageBlocked = false;
        },
        close: () =>
            new Promise((resolve) => {
                server.closeAllConnections();
                server.close(resolve);
            }),
    };
}
