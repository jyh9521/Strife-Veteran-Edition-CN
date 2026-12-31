import hashlib
import struct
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
import logo  # noqa: E402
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


    @unittest.skipUnless((ROOT / "build/fonts" / signs.FONT).exists(), "没有字体文件")
    def test_text_inside_frame(self):
        # 边框内侧的范围 (x1, y1, x2, y2)，单位是原版像素；店铺招牌的 y1 是图案下沿
        frames = {"SIGN01": (0, 0, 62, 7), "SIGN20": (0, 0, 64, 8), "SIGN15": (2, 43, 62, 64),
                  "SWEXIT01": (3, 14, 29, 23), "SWEXIT02": (3, 14, 29, 23),
                  "SWIRON05": (6, 65, 27, 71), "SWIRON06": (6, 65, 27, 71),
                  "SWSIGN01": (6, 75, 27, 81), "SWSIGN02": (6, 75, 27, 81),
                  "SWFORC04": (12, 61, 30, 65), "ROKTA0": (2, 16, 31, 20),
                  "GODSCRN1": (4, 0, 124, 124), "GODSCRN2": (4, 0, 124, 124),
                  "SIGN02": (0, 24, 64, 32), "SIGN05": (0, 24, 64, 32), "SIGN06": (0, 24, 64, 32),
                  "SIGN07": (0, 24, 64, 32), "SIGN08": (0, 24, 96, 32), "SIGN09": (8, 24, 56, 32),
                  "SIGN14": (0, 25, 64, 32), "BBOXA0": (1, 10, 23, 16)}
        font = signs.ImageFont.truetype(str(ROOT / "build/fonts" / signs.FONT), 200)
        font.set_variation_by_axes([700])
        texts = {r["texture"]: r["target"].split("|") for r in ld.read_tsv("signs.tsv")}
        for name, box in frames.items():
            style, _, lines = signs.SIGNS[name]
            canvas = np.zeros((128 * signs.K, 128 * signs.K), np.uint8)
            for text, line in zip(texts[name], lines):
                signs.draw_line(canvas, font, text, line, **signs.STYLES[style])
            ys, xs = np.nonzero(canvas)
            got = [v / signs.K for v in (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1)]
            self.assertTrue(got[0] >= box[0] and got[1] >= box[1] and got[2] <= box[2] and got[3] <= box[3],
                            f"{name}: {got} 超出 {box}")

    def test_layout_matches_table(self):
        rows = {r["texture"]: r["target"] for r in ld.read_tsv("signs.tsv")}
        self.assertEqual(set(rows), set(signs.SIGNS))
        for name, target in rows.items():
            self.assertEqual(len(target.split("|")), len(signs.SIGNS[name][2]), name)


class LogoTest(unittest.TestCase):
    @unittest.skipUnless((ROOT / "build/fonts" / logo.FONT).exists(), "没有字体文件")
    def test_pack(self):
        data = logo.build(ROOT / "build/fonts")
        self.assertEqual(struct.unpack_from("<4si", data), (b"CNLG", 2))
        end = 0
        for i, width in enumerate((320, 155)):
            _, x, y, w, h, _, areas, first, pixels = struct.unpack_from("<8s6hII", data, 8 + 28 * i)
            # 在原图范围内，引擎才会替换
            self.assertTrue(width // 2 + x >= 0 and width // 2 + x + w <= width and y >= 0)
            self.assertEqual(pixels, first + 8 * areas)
            end = pixels + 4 * w * h
        self.assertEqual(end, len(data))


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
