"""把译文表和字库打包成 strife-cn.wad。

数据格式见 docs/TECHNICAL.md，读取端是 engine/cn_text.c。
"""
import argparse
import math
import struct
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import locale_data
import logo
import signs

ROOT = Path(__file__).resolve().parent.parent
SS = 4  # 超采样倍数

# 名称: 字体, 字重, 字号, 横向拉伸, 字距, 各层描边宽度, 像素块大小
# 单位都是文字层像素，5 像素 = 原版 1 像素；像素块不为 0 时字形画成同样大小的方块，模仿原版的点阵字
# 游戏把 320x200 显示成 4:3，像素偏高，所以字形要横向加宽
FONTS = {
    "CNFONTS": ("NotoSansSC-VF.ttf", 650, 46, 1.12, 1, (0, 4), 0),
    "CNFONTB": ("NotoSansSC-VF.ttf", 780, 85, 1.12, 5, (0, 5, 10), 2.5),
    "CNFONTL": ("NotoSansSC-VF.ttf", 680, 40, 1.12, 2.5, (0,), 2.5),
    "CNFONTH": ("NotoSansSC-VF.ttf", 600, 45, 1.12, 2.5, (0, 5), 2.5),
}
GLYPH = struct.Struct("<IhhHHHHI")  # 对应 cnglyph_t
ASCII = "".join(chr(c) for c in range(32, 127))


def block_planes(font, ch: str, base: int, ascent: int, size: int, stretch: float,
                 strokes: tuple, px: float):
    """把字形缩到像素块网格上取黑白，再逐圈加粗得到描边层，最后放大。返回各层和左、上留白。"""
    pad = round(max(strokes) / px) + 1  # 留白，单位是像素块
    nx = math.ceil((font.getlength(ch) / SS * stretch + size * 0.3) / px) + 2 * pad
    ny = math.ceil(size * 1.25 / px) + 2 * pad
    ux, uy = px * SS / stretch, px * SS  # 一个像素块在超采样图里的大小
    im = Image.new("L", (math.ceil(nx * ux) + 1, math.ceil(ny * uy) + 1), 0)
    ImageDraw.Draw(im).text((pad * ux, pad * uy + base - ascent), ch, font=font, fill=255, anchor="la")
    grid = im.resize((nx, ny), Image.BOX, box=(0, 0, nx * ux, ny * uy)).point(lambda v: 255 * (v >= 112))
    rows = (np.arange(round(ny * px)) / px).astype(int)
    cols = (np.arange(round(nx * px)) / px).astype(int)
    planes = []
    for s in strokes:
        n = round(s / px)
        ring = grid.filter(ImageFilter.MaxFilter(2 * n + 1)) if n else grid
        planes.append(np.asarray(ring)[rows][:, cols])
    return planes, round(pad * px)


def render_font(path: Path, weight: int, size: int, stretch: float, gap: float,
                strokes: tuple, px: float, chars: list) -> bytes:
    font = ImageFont.truetype(str(path), size * SS)
    font.set_variation_by_axes([weight])
    ascent, _ = font.getmetrics()
    # 汉字的字身框：基线以上 0.88 em
    base = round(size * 0.88) * SS
    pad = (max(strokes) + 2) * SS
    glyphs, blobs = [], []
    offset = 16 + GLYPH.size * len(chars)
    for ch in chars:
        adv = font.getlength(ch)
        w = int(adv + 2 * pad + size * SS * 0.3)
        h = size * SS + 2 * pad + size * SS // 4
        left, top = round(pad * stretch / SS), round(pad / SS)
        planes = []
        if px:
            planes, left = block_planes(font, ch, base, ascent, size, stretch, strokes, px)
            top = left
        for s in strokes if not px else ():
            im = Image.new("L", (w, h), 0)
            ImageDraw.Draw(im).text((pad, pad + base - ascent), ch, font=font, fill=255,
                                    stroke_width=s * SS, stroke_fill=255, anchor="la")
            planes.append(np.asarray(im.resize(
                (round(w * stretch / SS), round(h / SS)), Image.LANCZOS)))
        stack = np.stack(planes)
        ys, xs = np.where(stack.max(axis=0) > 3)
        if len(ys):
            y1, y2, x1, x2 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        else:
            y1 = x1 = 0
            y2 = x2 = 1
        data = stack[:, y1:y2, x1:x2].tobytes()
        advance = round(adv * stretch / SS + gap)
        if px:  # 字距也落在网格上
            advance = round(round(adv * stretch / SS / px) * px + gap)
        glyphs.append(GLYPH.pack(ord(ch),
                                  int(x1) - left, int(y1) - top,
                                  int(x2 - x1), int(y2 - y1),
                                  advance, 0, offset))
        blobs.append(data)
        offset += len(data)
    return struct.pack("<4siii", b"CNFT", len(chars), len(strokes), size) + b"".join(glyphs + blobs)


def build_table(magic: bytes, table: dict) -> bytes:
    keys = sorted(table)
    pos = 8 + 16 * len(keys)
    head, text = [], []
    for k in keys:
        raw = table[k].encode("utf-8") + b"\0"
        head.append(struct.pack("<IIII", k & 0xFFFFFFFF, k >> 32, 0, pos))
        text.append(raw)
        pos += len(raw)
    return struct.pack("<4si", magic, len(keys)) + b"".join(head + text)


def write_wad(path: Path, lumps: list) -> None:
    body, directory = b"", b""
    pos = 12
    for name, data in lumps:
        data += b"\0" * (-len(data) % 4)
        directory += struct.pack("<ii8s", pos, len(data), name.encode())
        body += data
        pos += len(data)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack("<4sii", b"PWAD", len(lumps), pos) + body + directory)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--fonts", type=Path, default=ROOT / "build" / "fonts")
    ap.add_argument("--out", type=Path, default=ROOT / "build" / "strife-cn.wad")
    args = ap.parse_args()

    strings = locale_data.load_strings()
    subs = locale_data.load_subtitles()
    chars = sorted(set(ASCII) | {c for t in (*strings.values(), *subs.values()) for c in t if c >= " "})
    # 大字只用于菜单标题
    big = sorted(set(ASCII) | {c for r in locale_data.read_tsv("ui.tsv")
                               if r["role"] == "title" for c in r["target"]})
    label = sorted(set(ASCII) | {c for r in locale_data.read_tsv("ui.tsv")
                                 if r["role"] == "label" for c in r["target"]})
    helptext = sorted(set(ASCII) | {c for r in locale_data.read_tsv("ui.tsv")
                                    if r["source"].startswith("HELP:") for c in r["target"]})
    sets = {"CNFONTS": chars, "CNFONTB": big, "CNFONTL": label, "CNFONTH": helptext}

    lumps = [("CNTEXT", build_table(b"CNTX", strings)), ("CNSUBS", build_table(b"CNSB", subs))]
    for name, (file, *spec) in FONTS.items():
        lumps.append((name, render_font(args.fonts / file, *spec, sets[name])))
        print(name, len(sets[name]), "字")
    lumps.append(("CNSIGNS", signs.build(args.fonts)))
    lumps.append(("CNLOGO", logo.build(args.fonts)))
    write_wad(args.out, lumps)
    print(f"{args.out}: {len(strings)} 条译文，{len(subs)} 条字幕，{args.out.stat().st_size} 字节")


if __name__ == "__main__":
    main()
