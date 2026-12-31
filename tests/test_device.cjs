// node --test tests/test_device.cjs. No USB port or physical SD card is opened.
const test = require('node:test');
const assert = require('node:assert/strict');
const {createHash, webcrypto} = require('node:crypto');
const {readFileSync} = require('node:fs');
const {runInNewContext} = require('node:vm');
const {ReadableStream, WritableStream} = require('node:stream/web');

const source = readFileSync(require.resolve('../tools/web/device.js'), 'utf8');
const app = '/ext/apps/Tools/word_memo.fap';
const folder = '/ext/apps_data/word_memo/dicts';
const name = 'Week 1.txt';
const target = folder + '/' + name;
const data = Buffer.from('bird|小鸟\n');
const md5 = bytes => createHash('md5').update(bytes).digest('hex');
const denied = 'Storage error: access denied';
const conflict = 'Storage error: file/dir already exist';
const absent = 'Storage error: file/dir not exist';

function client(port) {
    const context = {
        navigator: {serial: {requestPort: async ({filters}) => {
            assert.equal(filters[0].usbVendorId, 0x0483);
            assert.equal(filters[0].usbProductId, 0x5740);
            return port;
        }}},
        TextEncoder, TextDecoder, Uint8Array, crypto: webcrypto, clearTimeout,
        setTimeout: (fn, ms) => setTimeout(fn, ms === 500 ? 0 : 100),
    };
    runInNewContext(source, context);
    return context.WordMemoDevice;
}

function fakePort(options = {}) {
    const commands = [], files = new Map(), dirs = new Set(['/ext']);
    const info = {
        hardware_model: 'Flipper Zero', hardware_target: 7, firmware_target: 7,
        firmware_api_major: 79, firmware_api_minor: 2, firmware_version: 'MNTM-009CN',
        firmware_origin_fork: 'Momentum', firmware_branch: 'mntm-009', ...options.info,
    };
    let controller, pending;
    const enqueue = text => {
        // Split echoes, CRLF and the trailing prompt across serial reads.
        const raw = Buffer.from(text);
        for (let i = 0; i < raw.length; i += 7) controller.enqueue(raw.subarray(i, i + 7));
    };
    const reply = text => enqueue((text ? text + '\r\n' : '') + '\r\n>: ');
    const readable = new ReadableStream({start(c) { controller = c; }});
    const writable = new WritableStream({write(bytes) {
        if (pending) {
            const {path, size} = pending;
            assert.equal(bytes.length, size);
            const previous = files.get(path) || Buffer.alloc(0);
            files.set(path, Buffer.concat([previous, bytes]));
            pending = null;
            if (!options.stall) reply(options.chunkError);
            return;
        }
        const text = Buffer.from(bytes).toString('ascii');
        assert.ok(text.endsWith('\r'));
        const cmd = text.slice(0, -1);
        commands.push(cmd);
        enqueue(cmd + '\r\n');
        if (cmd === 'device_info') {
            return reply(options.busy ? 'Other application is running, close it first' :
                Object.entries(info).map(([k, v]) => k.padEnd(30) + ': ' + v).join('\r\n'));
        }
        const match = cmd.match(/^storage (\w+) "([^"]+)"(?: "(.*?)"| (\d+))?$/);
        assert.ok(match, 'Unexpected device command ' + cmd);
        const [, op, path, dest, size] = match;
        const fault = options.inject?.(op, path, dest, files);
        if (fault !== undefined) return reply(fault);
        switch (op) {
            case 'stat':
                return reply(dirs.has(path) ? 'Directory' :
                    files.has(path) ? 'File, size: ' + files.get(path).length + 'b' : absent);
            case 'mkdir':
                assert.ok(dirs.has(path.slice(0, path.lastIndexOf('/'))));
                dirs.add(path);
                return reply('');
            case 'write_chunk':
                assert.match(path, /\/.wm-[a-f0-9]+\.tmp$/);
                assert.ok(Number(size) > 0 && Number(size) <= 8192);
                pending = {path, size: Number(size)};
                return enqueue('Ready\r\n');
            case 'md5':
                return reply(files.has(path) ? md5(files.get(path)) : absent);
            case 'rename':
            case 'copy':
                if (files.has(dest)) return reply(conflict);
                if (!files.has(path)) return reply(absent);
                files.set(dest, files.get(path));
                if (op === 'rename') files.delete(path);
                if (options.disconnectOnBackup && dest.endsWith('.bak')) return controller.close();
                return reply('');
            case 'remove':
                assert.match(path, /\.tmp$/);
                files.delete(path);
                return reply('');
            default: assert.fail('Unexpected operation ' + op);
        }
    }});
    return {
        readable, writable, commands, files, dirs, closed: 0,
        async open({baudRate}) {
            assert.equal(baudRate, 115200);
            enqueue('Flipper Zero\r\n>: ');
        },
        async close() {
            assert.ok(!readable.locked && !writable.locked);
            this.closed++;
        },
    };
}

// Synthetic ELF32 with an SDK v1 metadata section, no build artifact required.
function fap(major = 79, minor = 2, hardware = 7) {
    const file = Buffer.alloc(20000);
    file.writeUInt32LE(0x464c457f, 0);
    file.writeUInt16LE(0x0101, 4);
    file.writeUInt16LE(40, 18);
    file.writeUInt32LE(52, 32);
    file.writeUInt16LE(40, 46);
    file.writeUInt16LE(3, 48);
    file.writeUInt16LE(1, 50);
    file.writeUInt32LE(180, 92 + 16);
    file.writeUInt32LE(1, 132);
    file.writeUInt32LE(256, 132 + 16);
    file.writeUInt32LE(86, 132 + 20);
    file.write('.fapmeta', 181);
    file.writeUInt32LE(0x52474448, 256);
    file.writeUInt32LE(1, 260);
    file.writeUInt16LE(minor, 264);
    file.writeUInt16LE(major, 266);
    file.writeUInt16LE(hardware, 268);
    file.write('Word Memo', 276);
    file.fill(0x99, 512);
    return file;
}

const appData = fap(), oldApp = Buffer.from('previous app');
const install = (device, bytes = appData) => device.install(bytes, md5(bytes));

test('requestPort, fragmented startup, identity and idempotent release', async () => {
    const port = fakePort();
    const device = await client(port).connect();
    assert.deepEqual({...device.info}, {firmware: 'MNTM-009CN', origin: 'Momentum', branch: 'mntm-009',
        target: 7, major: 79, minor: 2});
    await device.close();
    await device.close();
    assert.equal(port.closed, 1);
    await assert.rejects(device.send(name, data), /重新连接/);
});

test('rejects wrong models, targets, unknown API and a busy device without further commands', async () => {
    for (const info of [{hardware_model: 'Other'}, {hardware_target: 6}, {firmware_target: 0},
                        {firmware_api_minor: '?'}]) {
        const port = fakePort({info});
        await assert.rejects(client().connect(port), /Flipper|API/);
        assert.deepEqual(port.commands, ['device_info']);
        assert.equal(port.closed, 1);
    }
    const port = fakePort({busy: true});
    await assert.rejects(client().connect(port), /退出.*qFlipper/);
    assert.equal(port.closed, 1);
});

test('refuses incompatible, malformed or corrupted local packages before SD access', async () => {
    const port = fakePort(), device = await client().connect(port);
    for (const bytes of [fap(78), fap(79, 3), fap(79, 2, 8), data, appData.subarray(0, 120)]) {
        await assert.rejects(install(device, bytes), /API|安装包/);
    }
    await assert.rejects(device.install(appData, md5(data)), /校验/);
    assert.deepEqual(port.commands, ['device_info']);
    await device.close();
});

test('fresh install, compatible newer device minor, progress and identical install skip', async () => {
    const port = fakePort({info: {firmware_api_minor: 3}}), device = await client().connect(port);
    const progress = [];
    await device.install(appData, md5(appData), n => progress.push(n));
    assert.deepEqual(port.files.get(app), appData);
    assert.equal(port.files.size, 1);
    assert.equal(progress[0], 0);
    assert.equal(progress.at(-1), 1);
    assert.ok(progress.length >= 5 && progress.every((v, i) => !i || v >= progress[i - 1]));
    port.commands.length = 0;
    assert.match(await install(device), /无需/);
    assert.ok(port.commands.every(cmd => /^storage (stat|md5) /.test(cmd)));
    await device.close();
});

test('upgrade retains an independently verified backup and unrelated user files', async () => {
    const port = fakePort(), device = await client().connect(port);
    port.files.set(app, oldApp).set(target, data);
    assert.match(await install(device), /\.bak/);
    const backup = [...port.files.keys()].find(path => path.endsWith('.bak'));
    assert.deepEqual(port.files.get(backup), oldApp);
    assert.deepEqual(port.files.get(app), appData);
    assert.deepEqual(port.files.get(target), data);
    await device.close();
});

test('failure during replacement or final verification restores the previous app', async () => {
    for (const fault of ['place', 'digest']) {
        const port = fakePort({inject(op, from, to, files) {
            if (fault === 'place' && from.endsWith('.tmp') && to === app) return denied;
            if (fault === 'digest' && op === 'md5' && from === app && files.get(app)?.equals(appData)) {
                return md5(data);
            }
        }});
        port.files.set(app, oldApp);
        const device = await client().connect(port);
        await assert.rejects(install(device), /恢复/);
        assert.deepEqual(port.files.get(app), oldApp);
        assert.ok(![...port.files.keys()].some(path => path.endsWith('.tmp')));
        await device.close();
    }
});

test('dictionary name validation and byte checksums around block boundaries', async () => {
    const port = fakePort(), device = await client().connect(port);
    for (const bad of ['词库.txt', 'bad\r.txt', '../w.txt', 'x".txt', 'bad.tsv', '.hidden.txt',
                       'x.txt\n', 'a'.repeat(92) + '.txt']) {
        await assert.rejects(device.send(bad, data), /ASCII/);
    }
    await assert.rejects(device.send(name, Buffer.alloc(0)), /空/);
    assert.deepEqual(port.commands, ['device_info']);
    for (const n of [1, 55, 56, 63, 64, 65, 8192, 8193]) {
        const bytes = Buffer.alloc(n, 0xfe);
        await device.send(n + '.txt', bytes);
        assert.deepEqual(port.files.get(folder + '/' + n + '.txt'), bytes);
    }
    await device.send(name, data);
    assert.deepEqual(port.files.get(target), data);
    await assert.rejects(device.send(name, oldApp), /同名/);
    assert.deepEqual(port.files.get(target), data);
    await device.close();
});

test('last-moment dictionary conflict never replaces an existing deck on either firmware', async () => {
    for (const origin of ['Momentum', 'Flipper Devices']) {
        const port = fakePort({info: {firmware_origin_fork: origin}, inject(op, from, to, files) {
            if (to === target) {
                assert.equal(op, origin === 'Momentum' ? 'rename' : 'copy');
                files.set(target, oldApp);
            }
        }});
        const device = await client().connect(port);
        await assert.rejects(device.send(name, data));
        assert.deepEqual([...port.files], [[target, oldApp]]);
        await device.close();
    }
});

test('rejects unexpected stat, write and checksum errors without touching any user path', async () => {
    for (const options of [
        {chunkError: denied},
        {inject: (op, path) => op === 'stat' && path === target ? 'unknown' : undefined},
        {inject: op => op === 'write_chunk' ? denied : undefined},
        {inject: op => op === 'md5' ? md5(oldApp) : undefined},
    ]) {
        const port = fakePort(options), device = await client().connect(port);
        await assert.rejects(device.send(name, data));
        assert.equal(port.files.size, 0);
        assert.ok(!port.commands.some(cmd => cmd.startsWith('storage rename')));
        await device.close();
    }
});

test('stalled chunk times out, rejects parallel writes and closes without another command', async () => {
    const port = fakePort({stall: true}), device = await client().connect(port);
    const pending = device.send(name, data);
    await assert.rejects(device.send('second.txt', data), /正在传输/);
    await assert.rejects(pending, /超时/);
    assert.match(port.commands.at(-1), /^storage write_chunk /);
    assert.equal(port.closed, 1);
});

test('disconnect during an upgrade names the original backup and sends no further commands', async () => {
    const port = fakePort({disconnectOnBackup: true});
    port.files.set(app, oldApp);
    const device = await client().connect(port);
    await assert.rejects(install(device), /备份 .*\.bak/);
    const backup = [...port.files.keys()].find(path => path.endsWith('.bak'));
    assert.deepEqual(port.files.get(backup), oldApp);
    assert.ok(port.commands.at(-1).endsWith(backup + '"'));
    assert.equal(port.closed, 1);
});

test('official copy succeeds, then removes its own temporary file', async () => {
    const port = fakePort({info: {firmware_origin_fork: 'Flipper Devices'}});
    const device = await client().connect(port);
    await device.send('Other application is running.txt', data);
    assert.deepEqual([...port.files], [[folder + '/Other application is running.txt', data]]);
    assert.ok(port.commands.some(cmd => cmd.startsWith('storage copy')));
    assert.ok(!port.commands.some(cmd => cmd.startsWith('storage rename')));
    await device.close();
});
