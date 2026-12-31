import hashlib
from pathlib import Path
import tempfile
import unittest

from tools import build_ecdict as ec
from tools.build_cet6_map import headwords


DICT_DIR = Path(__file__).resolve().parents[1] / "files" / "dicts"


class ECDictTests(unittest.TestCase):
    def test_clean_gloss(self):
        self.assertEqual(ec.short_gloss(r"n. 能力, 才干\n[经] 能力, 才能"), "能力；才干")
        self.assertEqual(ec.short_gloss(r"vt. 滥用, 虐待, 辱骂\nn. 滥用, 虐待"), "滥用；虐待；辱骂")
        self.assertEqual(ec.short_gloss(r"vt. 使...变短, 缩短\r\nvi. 缩写"), "使…变短；缩写；缩短")
        self.assertEqual(ec.short_gloss(r"[化] 含水层"), "含水层")
        self.assertEqual(ec.short_gloss("n. 谚语, 不能把长释义从某个字中间截断"), "谚语")
        self.assertEqual(ec.short_gloss("n. " + "长" * 16 + ", 短释义"), "短释义")

    def test_cet6_preserves_source_order_and_isolates_overrides(self):
        def record(word, tag):
            return dict(word=word, tag=tag, bnc="1", translation="n. 原义")

        rows = [
            record("zulu", "cet6 gre"), record("ＳＴＲＡＳＳＥ", "cet6"),
            record("street", "cet4 cet6"), record("alpha", "cet6"),
            record("Straße", "cet4"), record("ignored", "cet60"),
        ]
        decks = ec.build(rows, {"_cet6": {"zulu": "新义"}})
        self.assertEqual(decks["cet6"], ["zulu|新义", "STRASSE|原义", "street|原义", "alpha|原义"])
        self.assertEqual(decks["gre"], ["zulu|原义"])
        self.assertEqual(decks["common"], ["Straße|原义", "street|原义"])
        for word, value in [("Straße", "非六级"), ("zulu", "长" * 16), ("alpha", "English")]:
            with self.assertRaises(ValueError):
                ec.build(rows, {"_cet6": {word: value}})

    def test_cet6_contents(self):
        rows = (DICT_DIR / "cet6.txt").read_text(encoding="utf-8").splitlines()
        self.assertEqual(len(rows), 5407)
        self.assertIn("Jupiter|木星；朱庇特", rows)
        self.assertIn("supersonic|超音速的", rows)

    def test_cet6_keeps_words_shared_with_cet4(self):
        four, six = (set(headwords((DICT_DIR / name).read_bytes()))
                     for name in ("cet4.txt", "cet6.txt"))
        self.assertEqual(len(four & six), 3451)

    def test_exact_tags_rank_order_and_shared_corrections(self):
        def record(word, tag, rank):
            return dict(word=word, tag=tag, bnc=str(rank), translation="n. 原义")

        rows = [
            record("omega", "cet4 gre", 27), record("hi", "gk zk", 2),
            record("hello", "zk", 2), record("rare", "gk", 0),
            record("advanced", "toefl", 1), record("ignored", "cet40", 1),
        ]
        decks = ec.build(rows, {"hi": "你好"}, limit=2)
        self.assertEqual(decks["common"], ["hello|原义", "hi|你好"])
        self.assertEqual(decks["cet4"], ["omega|原义"])
        self.assertEqual(decks["gre"], decks["cet4"])
        self.assertEqual(decks["gk"], ["hi|你好", "rare|原义"])
        self.assertEqual(decks["zk"], ["hi|你好", "hello|原义"])
        with self.assertRaises(ValueError):
            ec.build(rows, {"missing": "缺失"})
        with self.assertRaises(ValueError):
            ec.build(rows * 2, {})

    def test_bad_csv_leaves_existing_assets_untouched(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            csv = path / "ecdict.csv"
            csv.write_bytes(b"word,translation,tag,bnc\n")
            cet4 = path / "cet4.txt"
            cet4.write_bytes(b"old")
            with self.assertRaises(ValueError):
                ec.generate(csv, path)
            self.assertEqual(cet4.read_bytes(), b"old")

    def test_new_assets(self):
        for key, size in ec.SIZES.items():
            rows = (DICT_DIR / (key + ".txt")).read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(rows), size, key)
            words = set()
            for row in rows:
                word, gloss = row.split("|")
                self.assertTrue(word.strip() and gloss.strip())
                self.assertRegex(gloss, "[一-鿿]")
                self.assertNotIn("\\", gloss)
                self.assertLessEqual(len(gloss), 15, word)
                self.assertNotIn(word.casefold(), words)
                words.add(word.casefold())
        self.assertIn("abandon|放弃；抛弃；遗弃", (DICT_DIR / "cet4.txt").read_text(encoding="utf-8"))

    def test_legacy_progress_keys_are_preserved(self):
        # The device keys its progress by both the path and all bytes, including comments.
        for key, sha in {
            "cet4": "33d904f2787f59248602d02f48f421048587e0e36b8a7a82943d3e4fa2ead5bc",
            "common": "9ff5ef85ab6e2b622b8985e6a44b9401ac52e220c80b4ade54f3e575ccd3c2a0",
            "gk": "15b1c4d3d5557860df2572e799df462f1a75b0f39b0855fc5354e229de9351d5",
            "gre": "1009089806e8262b154b26edde9f24fb41454080a7473eb8232a3a20671fca12",
            "toefl": "1bea0a6be9dc5f8b6e96e5d520f15c06b21ed8a0a1a300d05b7bd11979efd723",
            "zk": "c327a92add9d0e95d846002786e45fe2730ed800ea45ffcacdc53b6194d5c58d",
            "kaoyan": "88f342fd4ed050a6a0d53f113ee0e6d2f41256dda3bb84892d705020751d6ce8",
            "ielts": "35d4267fe5fb2fc312229075c463b245122f8a5b1e950b149b093dd5df216baf",
        }.items():
            self.assertEqual(hashlib.sha256((DICT_DIR / f"{key}.txt").read_bytes()).hexdigest(), sha)


if __name__ == "__main__":
    unittest.main()
