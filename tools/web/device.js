/* Offline Web Serial client for the Flipper Zero storage CLI. */
globalThis.WordMemoDevice = (() => {
    'use strict';

    const APP = '/ext/apps/Tools/word_memo.fap';
    const DICTS = '/ext/apps_data/word_memo/dicts';
    const EXIT_APPS = '请先退出 Flipper 上正在运行的应用，并关闭电脑上的 qFlipper 等串口工具。';
    const encoder = new TextEncoder();
    const hex = bytes => Array.from(bytes, x => x.toString(16).padStart(2, '0')).join('');

    // Match the device's "storage md5" transfer checksum (RFC 1321).
    function md5(bytes) {
        const data = new Uint8Array(Math.ceil((bytes.length + 9) / 64) * 64);
        data.set(bytes);
        data[bytes.length] = 0x80;
        const words = new DataView(data.buffer);
        words.setUint32(data.length - 8, bytes.length * 8, true);
        words.setUint32(data.length - 4, bytes.length >>> 29, true);
        const shift = [7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21];
        const table = Uint32Array.from({length: 64}, (_, i) => 2 ** 32 * Math.abs(Math.sin(i + 1)));
        const state = new Uint32Array([0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476]);
        for (let offset = 0; offset < data.length; offset += 64) {
            let [a, b, c, d] = state;
            for (let i = 0; i < 64; i++) {
                let f, j;
                if (i < 16) { f = (b & c) | (~b & d); j = i; }
                else if (i < 32) { f = (b & d) | (c & ~d); j = 5 * i + 1; }
                else if (i < 48) { f = b ^ c ^ d; j = 3 * i + 5; }
                else { f = c ^ (b | ~d); j = 7 * i; }
                const s = shift[(i >> 4) * 4 + (i & 3)];
                const x = a + f + table[i] + words.getUint32(offset + (j & 15) * 4, true);
                const next = (b + ((x << s) | (x >>> (32 - s)))) | 0;
                a = d; d = c; c = b; b = next;
            }
            state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        }
        state.forEach((value, i) => words.setUint32(4 * i, value, true));
        return hex(data.subarray(0, 16));
    }

    // ELF32 little-endian section table, then the SDK's .fapmeta v1 header.
    function checkApp(bytes, info) {
        const bad = () => { throw new Error('安装包缺少有效的 Word Memo 应用信息。'); };
        const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
        const u16 = pos => view.getUint16(pos, true);
        const u32 = pos => view.getUint32(pos, true);
        if (bytes.length < 52 || u32(0) !== 0x464c457f || u16(4) !== 0x0101 || u16(18) !== 40) bad();
        const table = u32(32), stride = u16(46), count = u16(48), names = u16(50);
        if (stride !== 40 || names >= count || table + count * stride > bytes.length) bad();
        const strings = u32(table + names * stride + 16);
        const matches = (pos, text) => [...text].every((ch, i) => bytes[pos + i] === ch.charCodeAt(0));
        for (let i = 0; i < count; i++) {
            const section = table + stride * i;
            if (!matches(strings + u32(section), '.fapmeta\0')) continue;
            const pos = u32(section + 16), size = u32(section + 20);
            if (size < 52 || pos + size > bytes.length || u32(pos) !== 0x52474448 ||
                u32(pos + 4) !== 1 || !matches(pos + 20, 'Word Memo\0')) bad();
            const major = u16(pos + 10), minor = u16(pos + 8), target = u16(pos + 12);
            if (target !== info.target || major !== info.major || minor > info.minor) {
                throw new Error(`此安装包需要 F${target} API ${major}.${minor}，设备是 F${info.target} API ${info.major}.${info.minor}。`);
            }
            return;
        }
        bad();
    }

    function identify(response) {
        const fields = Object.create(null);
        for (const line of response.split(/\r?\n/)) {
            const pair = line.match(/^([a-z_]+)\s*:\s*(.*?)\s*$/);
            if (pair) fields[pair[1]] = pair[2];
        }
        if (fields.hardware_model !== 'Flipper Zero' || fields.hardware_target !== '7' ||
            (fields.firmware_target && fields.firmware_target !== '7')) {
            throw new Error('未识别到 Flipper Zero F7，请重新选择 USB 设备。');
        }
        const version = part => /^\d{1,5}$/.test(part) && Number(part) <= 65535;
        if (!version(fields.firmware_api_major) || !Number(fields.firmware_api_major) ||
            !version(fields.firmware_api_minor)) {
            throw new Error('无法确认设备固件的 API 版本。');
        }
        return Object.freeze({
            firmware: fields.firmware_version || '未知版本',
            origin: fields.firmware_origin_fork || '',
            branch: fields.firmware_branch || '',
            major: Number(fields.firmware_api_major),
            minor: Number(fields.firmware_api_minor),
            target: Number(fields.hardware_target),
        });
    }

    async function timed(promise, ms = 10000) {
        let timer;
        try {
            return await Promise.race([promise, new Promise((_, reject) => {
                timer = setTimeout(() => reject(new Error('USB 通信超时。' + EXIT_APPS)), ms);
            })]);
        } finally {
            clearTimeout(timer);
        }
    }

    async function connect(port) {
        if (!port) {
            if (!globalThis.navigator?.serial) throw new Error('请用电脑上的 Chrome 或 Edge 打开。');
            port = await navigator.serial.requestPort({filters: [{usbVendorId: 0x0483, usbProductId: 0x5740}]});
        }
        const opening = port.open({baudRate: 115200, bufferSize: 65536});
        try {
            await timed(opening);
        } catch (error) {
            // A late open after timeout must not retain the OS serial port.
            Promise.resolve(opening).then(() => port.close()).catch(() => {});
            throw new Error('无法打开 USB 串口。' + EXIT_APPS + ' ' + error.message);
        }

        const decoder = new TextDecoder();
        let reader, writer, info, closing;
        let buffer = '', busy = false, broken = false;
        function close() {
            if (!closing) closing = (async () => {
                for (const stream of [reader, writer]) {
                    if (!stream) continue;
                    try {
                        if (stream === reader) await timed(reader.cancel(), 1000);
                        else if (broken && writer.abort) await timed(writer.abort(), 1000);
                    } catch { /* disconnected */ }
                    try { stream.releaseLock(); } catch { /* already released */ }
                }
                try { await timed(port.close(), 2000); } catch { /* disconnected */ }
            })();
            return closing;
        }

        // A lost prompt or timeout leaves the CLI state unknown, possibly waiting
        // for binary bytes. Never issue cleanup commands on a desynchronized link.
        async function io(task) {
            if (broken || closing) throw new Error('USB 连接已断开，请重新连接。');
            try {
                return await task();
            } catch (error) {
                broken = true;
                throw error;
            }
        }

        const write = bytes => io(() => timed(writer.write(bytes)));
        const until = (token, ms = 10000) => io(async () => {
            const end = Date.now() + ms;
            for (;;) {
                if (/other application is running, close it first/i.test(buffer)) throw new Error(EXIT_APPS);
                if (buffer.length > 65536) throw new Error('USB 返回数据异常，请重新连接。');
                const i = buffer.indexOf(token);
                if (i >= 0) {
                    const text = buffer.slice(0, i);
                    buffer = buffer.slice(i + token.length);
                    return text;
                }
                const remaining = end - Date.now();
                if (remaining <= 0) throw new Error('USB 通信超时。' + EXIT_APPS);
                const {value, done} = await timed(reader.read(), remaining);
                if (done) throw new Error('USB 已断开，请重新连接。');
                buffer += decoder.decode(value, {stream: true});
            }
        });

        async function begin(command) {
            await write(encoder.encode(command + '\r'));
            // Skip the startup banner and initial prompt, then consume the echo.
            await until(command + '\r\n');
        }

        function check(reply) {
            reply = reply.trim();
            if (reply) throw new Error('设备未能完成操作，请检查 SD 卡。' + reply.slice(0, 120));
        }

        async function command(text) {
            await begin('storage ' + text);
            return (await until('>: ', 30000)).trim();
        }

        async function stat(path) {
            const reply = await command(`stat "${path}"`);
            if (reply === 'Storage error: file/dir not exist') return null;
            if (reply === 'Directory') return 'dir';
            if (/^File, size: \d+b$/.test(reply)) return 'file';
            throw new Error(`无法确认 ${path} 的状态，请检查 SD 卡。 ${reply.slice(0, 100)}`);
        }

        async function hash(path) {
            const reply = await command(`md5 "${path}"`);
            if (!/^[a-f\d]{32}$/i.test(reply)) throw new Error(`无法校验 ${path}，请检查 SD 卡。`);
            return reply.toLowerCase();
        }

        async function directories(parent) {
            let dir = '/ext';
            for (const name of parent.slice(5).split('/')) {
                dir += '/' + name;
                const type = await stat(dir);
                if (type === 'file') throw new Error(`${dir} 已被文件占用。`);
                if (!type) check(await command(`mkdir "${dir}"`));
            }
        }

        async function absent(path) {
            if (await stat(path)) throw new Error(`设备上已有 ${path}，请改用新名称。`);
        }

        async function rename(from, to) {
            await absent(to);
            check(await command(`rename "${from}" "${to}"`));
        }

        async function transfer(path, bytes, expected, progress) {
            if (busy) throw new Error('正在传输，请等待本次操作结束。');
            if (broken || closing) throw new Error('请重新连接 USB。');
            if (!(bytes instanceof Uint8Array) || !bytes.length) throw new Error('文件内容为空。');
            const app = path === APP;
            if (app) checkApp(bytes, info);
            const digest = md5(bytes);
            if (app && digest !== String(expected).toLowerCase()) throw new Error('本地安装包校验失败。');

            const parent = path.slice(0, path.lastIndexOf('/'));
            const tag = hex(crypto.getRandomValues(new Uint8Array(8)));
            const temp = `${parent}/.wm-${tag}.tmp`;
            const backup = `${parent}/word_memo-${tag}.bak`;
            let old, staged = false, movingOld = false, backedUp = false, placed = false;
            busy = true;
            try {
                progress(0);
                await directories(parent);
                const type = await stat(path);
                if (type && !app) throw new Error('设备上已有同名词典，请换一个文件名。');
                if (type === 'dir') throw new Error(`${path} 已被文件夹占用。`);
                if (type) {
                    old = await hash(path);
                    if (old === digest) {
                        progress(1);
                        return '设备已安装相同版本的 Word Memo，无需重复安装。';
                    }
                }
                await absent(temp);
                for (let i = 0; i < bytes.length; i += 8192) {
                    const chunk = bytes.subarray(i, i + 8192);
                    await begin(`storage write_chunk "${temp}" ${chunk.length}`);
                    const status = await until('\r\n');
                    if (status !== 'Ready') {
                        if (status.startsWith('Storage error:')) {
                            await until('>: ');
                            check(status);
                        }
                        broken = true;
                        throw new Error('设备未准备好接收数据。' + EXIT_APPS);
                    }
                    staged = true;
                    await write(chunk);
                    check(await until('>: '));
                    progress(0.90 * (i + chunk.length) / bytes.length);
                }
                if (await hash(temp) !== digest) throw new Error('USB 传输校验失败，请重新发送。');
                progress(0.94);
                if (old) {
                    if (await hash(path) !== old) throw new Error('设备上的应用已变更，请重试。');
                    movingOld = true;
                    await rename(path, backup);
                    backedUp = true;
                    if (await hash(backup) !== old) throw new Error('旧版应用备份校验失败。');
                }

                // Momentum rename rejects collisions. Official firmware may
                // replace its target, so use its create-new copy for user files.
                if (!app && !/^momentum$/i.test(info.origin)) {
                    await absent(path);
                    check(await command(`copy "${temp}" "${path}"`));
                } else {
                    await rename(temp, path);
                    staged = false;
                }
                placed = true;
                if (await hash(path) !== digest) throw new Error('设备上的最终文件校验失败。');
                progress(1);
                if (!app) return '词典已发送并校验。请在 Word Memo 的词库页长按 OK 刷新。';
                return 'Word Memo 已安装并校验。' + (old ? `旧版已备份到 ${backup}。` : '');
            } catch (error) {
                if (movingOld && (broken || closing)) {
                    throw new Error(`${error.message} 重新连接后，请检查 ${path} 和备份 ${backup}。`);
                }
                if (backedUp) {
                    try {
                        if (placed) await rename(path, `${parent}/word_memo-${tag}.failed`);
                        await rename(backup, path);
                        if (await hash(path) !== old) throw new Error();
                    } catch {
                        throw new Error(`${error.message} 请检查 ${path} 及备份 ${backup}。`);
                    }
                    throw new Error(error.message + ' 已恢复旧版应用。');
                }
                throw error;
            } finally {
                if (staged && !broken && !closing) {
                    try { await command(`remove "${temp}"`); } catch { /* hidden temp only */ }
                }
                busy = false;
                if (broken) await close();
            }
        }

        try {
            if (port.setSignals) await timed(port.setSignals({dataTerminalReady: true}));
            reader = port.readable.getReader();
            writer = port.writable.getWriter();
            // Newer official and Momentum shells print their banner during startup.
            await new Promise(resolve => setTimeout(resolve, 500));
            await begin('device_info');
            info = identify(await until('>: '));
        } catch (error) {
            await close();
            throw error;
        }
        return Object.freeze({
            info,
            close,
            install(bytes, expectedMD5, onProgress = () => {}) {
                return transfer(APP, bytes, expectedMD5, onProgress);
            },
            async send(name, bytes, onProgress = () => {}) {
                if (typeof name !== 'string' || name.length > 95 ||
                    !/^[a-z0-9_-][a-z0-9_ .-]*\.txt$/i.test(name)) {
                    throw new Error('请使用不超过 95 字符的 ASCII 文件名，例如 my_words.txt。');
                }
                return transfer(DICTS + '/' + name, bytes, null, onProgress);
            },
        });
    }

    return Object.freeze({connect});
})();
