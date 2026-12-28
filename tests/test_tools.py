import hashlib
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tests")]
import check_text  # noqa: E402
import install  # noqa: E402
import locale_data as ld  # noqa: E402
import signs  # noqa: E402


class LocaleTest(unittest.TestCase):
    def test_key_ignores_case_and_spacing(self):
        self.assertEqual(ld.text_key("You  picked_up\nthe key. "), ld.text_key("YOU PICKED UP THE KEY."))
        self.assertNotEqual(ld.text_key("KEY"), ld.text_key("KEYS"))

    def test_known_hash(self):
        # FNV-1a 64 位的公开测试值
        self.assertEqual(ld.text_key("A"), 0xAF63FC4C860222EC)

    def test_tables(self):
        self.assertEqual(check_text.main(), 0)


class SignsTest(unittest.TestCase):
    def test_apply(self):
        # 先用下方像素填补，再叠加；0 不改
        k = signs.K
        px = np.array([[1, 2], [3, 4], [5, 6]])
        over = np.zeros((k, k), np.uint8)
        over[0, 0] = 99
        out = signs.apply(px, [(0, 0, 2, 2, -signs.BELOW)], 1, 0, over)
        self.assertEqual(out.shape, (3 * k, 2 * k))
        self.assertEqual(out[0, k], 99)
        self.assertEqual(out[0, k + 1], 6)
        self.assertEqual(out[2 * k - 1, 0], 5)

    def test_layout_matches_table(self):
        rows = {r["texture"]: r["target"] for r in ld.read_tsv("signs.tsv")}
        self.assertEqual(set(rows), set(signs.SIGNS))
        for name, target in rows.items():
            self.assertEqual(len(target.split("|")), len(signs.SIGNS[name][2]), name)


class InstallTest(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.dir = Path(t.name)
        self.game = self.dir / "game"
        self.game.mkdir()
        (self.game / install.EXE).write_bytes(b"original")
        self.exe, self.pack = self.dir / "new.exe", self.dir / "cn.wad"
        self.exe.write_bytes(b"new")
        self.pack.write_bytes(b"wad")
        self.hash = hashlib.sha256(b"original").hexdigest()

    def test_install_twice_then_restore(self):
        for _ in range(2):
            install.install(self.game, self.exe, self.pack, self.hash)
            self.assertEqual((self.game / install.EXE).read_bytes(), b"new")
            self.assertEqual((self.game / install.BACKUP).read_bytes(), b"original")
        install.restore(self.game, self.hash)
        self.assertEqual([p.name for p in self.game.iterdir()], [install.EXE])
        self.assertEqual((self.game / install.EXE).read_bytes(), b"original")

    def test_unknown_exe_untouched(self):
        (self.game / install.EXE).write_bytes(b"other")
        with self.assertRaises(SystemExit):
            install.install(self.game, self.exe, self.pack, self.hash)
        self.assertEqual([p.name for p in self.game.iterdir()], [install.EXE])
        self.assertEqual((self.game / install.EXE).read_bytes(), b"other")


if __name__ == "__main__":
    unittest.main()
