"use strict";

const {test} = require("node:test");
const assert = require("node:assert/strict");
require("../tools/web/dictionary.js");
const {convert} = globalThis.WordMemoDictionary;

test("mixed decks preserve order and normalize BOM, quoted newlines and Unicode", () => {
    const files = [
        {name: "input.CSV", text: '\uFEFF# note\r\n音标,中文释义,单词\r\n?, "甲, 乙\r\n丙", ＡＢＣ \r\n?,咖啡,cafe\u0301\r\n'},
        {name: "note.tsv", text: "front\tback\nABC\t甲, 乙 丙\nUS\t美国\nus\t我们\n"},
        {name: "text.txt", text: "  # ignored\r\n\r\n ABC  |  字母 | 基础 \n"},
        {name: "qwerty.json", text: '[{"name":"café","trans":["咖啡","咖啡馆","咖啡馆"]}]'},
    ];
    const result = convert(files);
    assert.deepEqual(result, {
        text: "ABC|甲, 乙 丙；字母 | 基础\ncafé|咖啡；咖啡馆\nUS|美国\nus|我们\n",
        count: 4, duplicates: 3, missing: [], errors: [],
    });
    const again = convert([{name: "clean.txt", text: result.text}, files[3]]);
    assert.equal(again.text, result.text);
});

test("tab exports, escaped quotes and reversed spreadsheet headers", () => {
    const result = convert([
        {name: "notes.txt", text: '# demo\r中文\t单词\r"招呼|你好"\thi'},
        {name: "two.csv", text: 'term,definition,translation\nsay,verb,"说""你好"""\n'},
    ]);
    assert.deepEqual(result.errors, []);
    assert.equal(result.text, 'hi|招呼|你好\nsay|说"你好"\n');
});

test("JSON records, maps, wrappers and case-insensitive merging", () => {
    const result = convert([
        {name: "terms.json", text: '{"entries":[["Straße","一"],{"word":"STRASSE","meaning":"二"}]}'},
        {name: "map.json", text: '{"10":"十","2":"二","straße":["一","三"],"cat":"猫"}'},
        {name: "one.json", text: '{"name":"Cat","trans":"猫咪"}'},
        {name: "escaped.json", text: JSON.stringify({braces: '{"key":1}', "__safe": "ok"})},
    ], {ignoreCase: true});
    assert.deepEqual(result.errors, []);
    assert.equal(result.duplicates, 3);
    assert.equal(result.text, 'Straße|一；二；三\n10|十\n2|二\ncat|猫；猫咪\nbraces|{"key":1}\n__safe|ok\n');
});

test("malformed input reports filename and physical line or JSON record", () => {
    const result = convert([
        {name: "malformed.txt", text: "bad\n|\nfoo|\nbar|a\x00b\nok|好\n"},
        {name: "multi.csv", text: 'word,meaning\n"has\nspace",换行\nbad\n'},
        {name: "empty.json", text: '[{"name":"x","trans":[]}, null, ["word",42]]'},
    ]);
    assert.equal(result.text, "ok|好\nhas space|换行\n");
    assert.equal(result.errors.length, 8);
    assert.match(result.errors[3], /^malformed\.txt:4 /);
    assert.match(result.errors[4], /^multi\.csv:4 /);
    assert.match(result.errors[7], /^empty\.json:第 3 条/);
});

test("no silent loss from bad quotes, extra columns, invalid JSON or duplicate keys", () => {
    const result = convert([
        {name: "unclosed.csv", text: 'word,meaning\ncat,"open'},
        {name: "extra.csv", text: "word,meaning\ncut,剪,切"},
        {name: "stray.tsv", text: 'cat\t"猫"1'},
        {name: "bad.json", text: "["},
        {name: "duplicate.json", text: '{"entries":[{"name":"x",\n"na\\u006de":"y","trans":"字"}]}'},
    ]);
    assert.equal(result.text, "");
    assert.equal(result.count, 0);
    assert.equal(result.errors.length, 5);
    assert.match(result.errors[0], /^unclosed\.csv:2 /);
    assert.match(result.errors[4], /^duplicate\.json:2 JSON 重复键/);
    assert.ok(convert([{name: "nothing.txt", text: "# nothing"}]).errors.length);
});

test("UTF-8 byte caps preserve both boundaries and previous accepted entries", () => {
    const word = "字".repeat(31) + "ab";
    const meaning = "义".repeat(170) + "x";
    const text = word + "|" + meaning + "\n" + word + "c|过长\nlong|" + meaning + "z\n" + word + "|追加超长";
    const result = convert([{name: "bytes.txt", text}]);
    assert.equal(result.text, word + "|" + meaning + "\n");
    assert.equal(result.errors.length, 3);
    assert.equal(result.duplicates, 0);
});

test("missing characters are unique code points and remain in output", () => {
    const seen = new Set();
    const result = convert([{name: "chars.txt", text: "rare|𠀀龘𠀀\ninvalid|x\u200By"}], {
        supportsChar(ch) {
            assert.ok(!seen.has(ch));
            seen.add(ch);
            return ch !== "𠀀" && ch !== "龘";
        },
    });
    assert.equal(result.text, "rare|𠀀龘𠀀\n");
    assert.deepEqual(result.missing, ["龘", "𠀀"]);
    assert.equal(result.errors.length, 1);
});

test("entry limit applies after deduplication", () => {
    const text = "0|词\n" + Array.from({length: 16385}, (_, i) => i + "|词").join("\n");
    const result = convert([{name: "limit.txt", text}]);
    assert.equal(result.count, 16384);
    assert.equal(result.duplicates, 1);
    assert.equal(result.errors.length, 1);
    assert.match(result.errors[0], /^limit\.txt:16386 .*16384/);
});
