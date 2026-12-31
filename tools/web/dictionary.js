// Keep these rules in sync with tools/import_dict.py. No DOM or file access.
(() => {
    "use strict";

    const encoder = new TextEncoder();
    const wordKeys = ["word", "name", "term", "headword", "front", "单词", "词条", "英文", "词头"];
    const meaningKeys = [
        "meaning", "translation", "trans", "translations", "释义", "中文", "中文释义",
        "翻译", "词义", "definition", "back",
    ];

    function columns(keys) {
        const positions = new Map(keys.map((key, i) => [key.trim().toLowerCase(), i]));
        const word = wordKeys.find(key => positions.has(key));
        const meaning = meaningKeys.find(key => positions.has(key));
        return word && meaning ? [positions.get(word), positions.get(meaning)] : null;
    }

    function detectFormat(name, text) {
        const extension = /\.(csv|tsv|json)$/i.exec(name);
        if (extension) return extension[1].toLowerCase();
        for (const line of text.split("\n")) {
            if (line.trimStart().startsWith("#")) continue;
            const separator = line.match(/[|\t]/);
            if (separator) return separator[0] === "|" ? "txt" : "tsv";
            if (line.includes(",")) return "csv";
        }
        return "txt";
    }

    function* pipeRows(text) {
        let line = 0;
        for (const raw of text.split("\n")) {
            const at = raw.indexOf("|");
            yield [++line, at < 0 ? [raw] : [raw.slice(0, at), raw.slice(at + 1)]];
        }
    }

    // Normalized LF input. Keep physical line numbers across quoted newlines.
    function* delimitedRows(text, delimiter) {
        let i = 0, line = 1;
        while (i < text.length) {
            const start = line, row = [];
            while (true) {
                while (text[i] === " ") i++;
                let value = "";
                if (text[i] === '"') {
                    i++;
                    while (true) {
                        if (i === text.length) throw new Error(start + " 引号未闭合");
                        const c = text[i++];
                        if (c === '"') {
                            if (text[i] !== '"') break;
                            i++;
                        }
                        if (c === "\n") line++;
                        value += c;
                    }
                    if (i < text.length && text[i] !== delimiter && text[i] !== "\n") {
                        throw new Error(start + " 结束引号后需要分隔符或换行");
                    }
                } else {
                    const from = i;
                    while (i < text.length && text[i] !== delimiter && text[i] !== "\n") i++;
                    value = text.slice(from, i);
                }
                row.push(value);
                if (text[i] !== delimiter) break;
                i++;
            }
            yield [start, row];
            if (text[i] === "\n") {
                i++;
                line++;
            }
        }
    }

    function* tableRows(text, format) {
        const rows = format === "txt" ? pipeRows(text) : delimitedRows(text, format === "csv" ? "," : "\t");
        let first = true, indices, width;
        for (const [line, cells] of rows) {
            if (cells[0].trimStart().startsWith("#") || (cells.length === 1 && !cells[0].trim())) continue;
            if (first) {
                first = false;
                indices = columns(cells);
                width = cells.length;
                if (indices) continue;
            }
            const row = indices && cells.length <= width
                ? indices.filter(i => i < cells.length).map(i => cells[i]) : cells;
            yield [line, row];
        }
    }

    // JSON.parse drops duplicate keys. Scan validated JSON strings, tracking
    // each object's keys separately, and preserve order even for numeric keys.
    function jsonKeys(text) {
        const stack = [];
        let first;
        for (const match of text.matchAll(/"(?:\\.|[^"\\])*"(\s*:)?|[{}]/g)) {
            if (match[0] === "{") {
                const keys = new Set();
                if (!first) first = keys;
                stack.push(keys);
            } else if (match[0] === "}") {
                stack.pop();
            } else if (match[1]) {
                const key = JSON.parse(match[0].slice(0, -match[1].length));
                const keys = stack[stack.length - 1];
                if (keys.has(key)) {
                    const line = text.slice(0, match.index).split("\n").length;
                    throw new Error(line + " JSON 重复键 " + key + "，多个释义请使用数组");
                }
                keys.add(key);
            }
        }
        return first;
    }

    function* jsonRows(text) {
        let data;
        try {
            data = JSON.parse(text);
        } catch (error) {
            const match = /position (\d+)/.exec(error.message);
            const where = match ? text.slice(0, Number(match[1])).split("\n").length + " " : "";
            throw new Error(where + "JSON 格式错误，" + error.message);
        }
        const keys = jsonKeys(text);
        if (data && typeof data === "object" && !Array.isArray(data)) {
            if (columns(Object.keys(data))) {
                data = [data];
            } else {
                const wrapper = ["words", "entries", "data", "items"].find(key => {
                    const items = data[key];
                    return Array.isArray(items) && (!items.length || (items[0] && typeof items[0] === "object"));
                });
                data = wrapper ? data[wrapper] : Array.from(keys, key => [key, data[key]]);
            }
        }
        if (!Array.isArray(data)) throw new Error("JSON 顶层需要数组或对象");
        for (const [index, item] of data.entries()) {
            let row = [];
            if (Array.isArray(item)) {
                row = item;
            } else if (item && typeof item === "object") {
                const names = Object.keys(item);
                const indices = columns(names);
                if (indices) row = indices.map(i => item[names[i]]);
            }
            yield ["第 " + (index + 1) + " 条", row];
        }
    }

    function clean(value, form = "NFC") {
        if (typeof value !== "string") throw new Error("单词及释义必须为文本");
        const text = value.normalize(form).replace(/[\p{White_Space}\u001c-\u001f]+/gu, " ");
        if (/[\p{Cc}\p{Cs}\p{Cf}]/u.test(text)) throw new Error("含控制字符或不可见格式字符");
        return text.trim();
    }

    // Per-code-point conversion handles final sigma and multi-letter folds (e.g. ß).
    function fold(word) {
        return Array.from(word, c => c === "ı" ? c : c.toLowerCase().toUpperCase().toLowerCase()).join("");
    }

    function merge(entries, row, ignoreCase) {
        if (row.length > 2) throw new Error("列数过多，多列文件请加表头，CSV 中含逗号的释义需用双引号包围");
        if (row.length !== 2) throw new Error("缺少单词或释义列");
        const word = clean(row[0], "NFKC");
        if (!word || word.startsWith("#") || word.includes("|")) {
            throw new Error("单词不能为空、以 # 开头或包含 |");
        }
        if (encoder.encode(word).length > 95) throw new Error("单词超过 95 字节");

        const key = ignoreCase ? fold(word) : word;
        const previous = entries.get(key);
        // Work on a copy so an oversized translation cannot corrupt an earlier entry.
        const senses = new Set(previous ? previous.senses : []);
        let empty = true;
        for (const item of Array.isArray(row[1]) ? row[1] : [row[1]]) {
            for (const sense of clean(item).split("；")) {
                if (!sense.trim()) continue;
                senses.add(sense.trim());
                empty = false;
            }
        }
        if (empty) throw new Error("释义为空");
        if (encoder.encode([...senses].join("；")).length > 511) throw new Error("合并后的释义超过 511 字节");
        if (!previous && entries.size >= 16384) throw new Error("超过 16384 词，请拆分词库");
        entries.set(key, {word: previous ? previous.word : word, senses});
        return !!previous;
    }

    // The caller can preview valid rows, but must block a strict export on any error.
    function convert(files, {ignoreCase = false, supportsChar} = {}) {
        const entries = new Map(), errors = [];
        let duplicates = 0;
        for (const {name, text: raw} of files) {
            try {
                const text = raw.replace(/^\uFEFF/, "").replace(/\r\n?/g, "\n");
                const format = detectFormat(name, text);
                const rows = format === "json" ? jsonRows(text) : tableRows(text, format);
                for (const [location, row] of rows) {
                    try {
                        if (merge(entries, row, ignoreCase)) duplicates++;
                    } catch (error) {
                        errors.push(name + ":" + location + " " + error.message);
                    }
                }
            } catch (error) {
                errors.push(name + ":" + error.message);
            }
        }
        if (!entries.size && !errors.length) errors.push("没有可导入的词条");
        const lines = Array.from(entries.values(), entry => entry.word + "|" + [...entry.senses].join("；"));
        const missing = supportsChar ? [...new Set(lines.join(""))].filter(c => !supportsChar(c)) : [];
        missing.sort((a, b) => a.codePointAt(0) - b.codePointAt(0));
        const text = lines.length ? lines.join("\n") + "\n" : "";
        return {text, count: entries.size, duplicates, missing, errors};
    }

    globalThis.WordMemoDictionary = {convert};
})();
