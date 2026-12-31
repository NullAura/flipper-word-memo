(() => {
    "use strict";
    const $ = id => document.getElementById(id);
    const bundle = JSON.parse($("bundle").textContent);
    const binary = text => Uint8Array.from(atob(text), ch => ch.charCodeAt(0));
    const assets = binary(bundle.assets);
    const encoder = new TextEncoder();
    const usb = !!navigator.serial && window.isSecureContext;
    let inputs = [], deck = null, generation = 0, busy = false;

    const gallery = $("gallery");
    $("enlarge").onclick = () => gallery.showModal();
    $("closeGallery").onclick = () => gallery.close();
    const frames = gallery.querySelectorAll(".display img");
    const choices = gallery.querySelectorAll(".switches button");
    choices.forEach((choice, i) => {
        choice.onclick = () => {
            frames.forEach((img, n) => { img.hidden = n !== i; });
            choices.forEach((btn, n) => btn.setAttribute("aria-pressed", String(n === i)));
        };
    });

    function appBytes(build) {
        const first = binary(build.prefix), last = binary(build.suffix);
        const whole = new Uint8Array(first.length + assets.length + last.length);
        whole.set(first);
        whole.set(assets, first.length);
        whole.set(last, first.length + assets.length);
        return whole;
    }

    // Same fixed-stride asset and coverage rules as wm_font.c.
    function supportsChar(ch) {
        if (" \u00a0\u3000".includes(ch)) return true;
        const cp = ch.codePointAt(0);
        let offset = bundle.fontOffset + 8;
        for (const [start, end] of [[32, 0x4ff], [0x2000, 0x26ff], [0x3000, 0x9fff], [0xff00, 0xffef]]) {
            if (cp >= start && cp <= end) {
                offset += (cp - start) * 32;
                return assets.subarray(offset, offset + 32).some(b => b !== 0);
            }
            offset += (end - start + 1) * 32;
        }
        return false;
    }

    function download(bytes, filename) {
        const a = document.createElement("a");
        a.href = URL.createObjectURL(new Blob([bytes], {type: "application/octet-stream"}));
        a.download = filename;
        document.body.append(a);
        a.click();
        a.remove();
        setTimeout(() => URL.revokeObjectURL(a.href), 30000);
    }

    function notice(area, message = "", style = "") {
        area.hidden = !message;
        area.textContent = message;
        area.className = style;
    }

    function buttons() {
        const valid = deck?.count > 0 && !deck.errors.length;
        $("send").disabled = busy || !valid || !usb;
        $("save").disabled = busy || !valid;
        $("install").disabled = busy || !usb;
        for (const id of ["drop", "clear", "name", "example", "encoding", "fold"]) {
            $(id).disabled = busy;
        }
    }

    function manual(open) {
        $("manual").hidden = !open;
        $("manualToggle").setAttribute("aria-expanded", String(open));
    }
    $("manualToggle").onclick = () => manual($("manual").hidden);
    for (const build of bundle.builds) {
        const btn = document.createElement("button");
        const version = document.createElement("small");
        const text = document.createElement("span");
        text.textContent = build.title;
        version.textContent = "API " + build.major + "." + build.minor;
        text.append(version);
        btn.append($("save").firstElementChild.cloneNode(true), text);
        btn.onclick = () => download(appBytes(build), "word_memo.fap");
        $("versions").append(btn);
    }

    function showResult() {
        $("summary").textContent = deck.count + " 个单词 · 合并 " + deck.duplicates + " 条重复记录";
        $("preview").hidden = !deck.count;
        const body = $("preview").querySelector("tbody");
        body.replaceChildren();
        for (const line of deck.text.split("\n", 5).filter(Boolean)) {
            const row = body.insertRow(), separator = line.indexOf("|");
            row.insertCell().textContent = line.slice(0, separator);
            row.insertCell().textContent = line.slice(separator + 1);
        }
        if (deck.count > 5) $("summary").append(" · 预览前 5 条");
        const errors = deck.errors.length
            ? "请修正 " + deck.errors.length + " 处问题后重新选择文件\n" + deck.errors.slice(0, 5).join("\n") : "";
        notice($("errors"), errors, "error");
        const warning = deck.missing.length
            ? "有 " + deck.missing.length + " 种字符在设备上会显示为占位符，原文会保留。\n" +
              deck.missing.slice(0, 10).map(c => c + " (U+" + c.codePointAt(0).toString(16).toUpperCase() + ")").join("  ") : "";
        notice($("warning"), warning, "info");
        buttons();
    }

    async function convert() {
        if (!inputs.length) return;
        const id = ++generation;
        deck = null;
        buttons();
        $("result").hidden = false;
        $("preview").hidden = true;
        $("sources").textContent = inputs.map(f => f.name).join(" · ");
        $("summary").textContent = "正在整理词表…";
        for (const key of ["sendStatus", "errors", "warning"]) notice($(key));
        try {
            const decoder = new TextDecoder($("encoding").value, {fatal: true});
            const records = [];
            for (const file of inputs) {
                const text = file.example || decoder.decode(await file.arrayBuffer());
                if (id !== generation) return;
                records.push({name: file.name, text});
            }
            deck = WordMemoDictionary.convert(records, {ignoreCase: $("fold").checked, supportsChar});
            showResult();
        } catch (error) {
            if (id !== generation) return;
            $("summary").textContent = "无法读取词表";
            notice($("errors"), "请检查文件和所选编码。Excel 工作簿请先另存为 CSV。\n" + error.message, "error");
        }
    }

    function select(files) {
        if (busy || !files.length) return;
        inputs = Array.from(files);
        const stem = inputs[0].name.replace(/\.[^.]+$/, "");
        $("name").value = inputs.length === 1 && /^[a-z0-9_-][a-z0-9_ .-]{0,90}$/i.test(stem) ? stem : "my_words";
        convert();
    }
    $("drop").onclick = () => $("pick").click();
    $("pick").onchange = () => {
        select($("pick").files);
        $("pick").value = "";
    };
    for (const type of ["dragover", "drop"]) window.addEventListener(type, e => e.preventDefault());
    $("drop").ondragover = () => $("drop").classList.add("over");
    $("drop").ondragleave = () => $("drop").classList.remove("over");
    $("drop").ondrop = e => {
        $("drop").classList.remove("over");
        select(e.dataTransfer.files);
    };
    $("example").onclick = () => select([{name: "sample.txt", example: bundle.example}]);
    $("clear").onclick = () => {
        generation++;
        inputs = [];
        deck = null;
        $("result").hidden = true;
        $("sources").textContent = "";
        $("preview").querySelector("tbody").replaceChildren();
        for (const key of ["sendStatus", "errors", "warning"]) notice($(key));
        buttons();
    };
    $("encoding").onchange = $("fold").onchange = convert;
    $("name").oninput = () => notice($("sendStatus"));

    function filename(forUsb) {
        const name = $("name").value.trim().replace(/\.txt$/i, "") + ".txt";
        if (/^[.]|[<>:"/\\|?*\u0000-\u001f]/.test(name) || encoder.encode(name).length > 95) {
            throw new Error("请填写有效的文件名，含 .txt 后缀最多 95 字节。");
        }
        if (forUsb && !/^[a-z0-9_-][a-z0-9_ .-]*\.txt$/i.test(name)) {
            throw new Error("USB 发送请使用英文文件名，例如 my_words。中文文件名可用「保存 TXT」后手动复制。");
        }
        return name;
    }

    $("save").onclick = () => {
        try {
            const name = filename(false);
            download(encoder.encode(deck.text), name);
            notice($("sendStatus"), "已生成 " + name + "。手动安装请复制到 SD 卡的 apps_data/word_memo/dicts/。", "success");
        } catch (error) {
            notice($("sendStatus"), error.message, "error");
        }
    };

    async function transfer(install) {
        if (busy) return;
        const status = $(install ? "installStatus" : "sendStatus");
        let connection;
        try {
            const name = install ? "" : filename(true);
            busy = true;
            buttons();
            notice(status, "请在浏览器弹窗中选择 Flipper Zero…");
            connection = await WordMemoDevice.connect();
            const {major, minor, firmware} = connection.info;
            const build = bundle.builds.find(b => b.major === major && minor >= b.minor);
            if (install && !build) {
                throw new Error("固件 " + firmware + " 的 API " + major + "." + minor +
                    " 与本包不匹配，未写入设备。请使用与固件匹配的构建。");
            }
            const bar = document.createElement("progress");
            bar.max = 1;
            const caption = document.createElement("span");
            status.replaceChildren(caption, bar);
            const update = ratio => {
                bar.value = ratio;
                caption.textContent = firmware + " · " + (install ? "安装 " + build.title : "发送 " + name)
                    + " · " + (ratio >= 0.9 ? "正在校验" : Math.round(ratio * 100) + "%") + "，请勿断开 USB。";
            };
            const message = install
                ? await connection.install(appBytes(build), build.md5, update)
                : await connection.send(name, encoder.encode(deck.text), update);
            notice(status, message + (install ? " 在设备的 Apps → Tools 中打开 Word Memo。" : ""), "success");
        } catch (error) {
            const cancelled = error.name === "NotFoundError";
            notice(status, cancelled ? "已取消设备选择。" : error.message, cancelled ? "" : "error");
        } finally {
            if (connection) await connection.close();
            busy = false;
            buttons();
        }
    }
    $("install").onclick = () => transfer(true);
    $("send").onclick = () => transfer(false);
    window.addEventListener("beforeunload", e => {
        if (busy) { e.preventDefault(); e.returnValue = ""; }
    });
    $("unsupported").hidden = usb;
    manual(!usb);
    buttons();
})();
