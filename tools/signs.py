"""场景贴图上的文字：招牌、出口牌、门锁等。

译文在 locales/zh-CN/signs.tsv，这里决定擦掉哪里、写在哪里、用什么颜色。
生成的 CNSIGNS 只有新画的字，不含原版图片；引擎读入原版贴图后在内存中叠加，见 cn_signs.c。
"""
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import locale_data

K = 2            # 贴图放大倍数
# 擦除区的特殊颜色
PLATE = 0        # 招牌底板：底色加零星杂点
UPDOWN = -1      # 用同一列上下最近的原版像素填补
BELOW = -2       # 只用下方的像素
FONT = "NotoSansSC-VF.ttf"

# 颜色都是游戏调色板的序号，取自原图：字的颜色从上到下排列，halo 是外圈
STYLES = {
    "sign":    dict(ink=[223], halo=204, ring=2),
    "burnt":   dict(ink=[63], halo=205, ring=2),
    "cloth":   dict(ink=[71, 70, 69, 68, 67], halo=31),
    "confess": dict(ink=[224], halo=102),
    "perish":  dict(ink=[236], halo=104),
    "exit":    dict(ink=[242, 241, 241, 242], halo=246),
    "exitlit": dict(ink=[226, 224, 224, 226], halo=234),
    "locked":  dict(ink=[235, 236, 236], halo=None),
    "open":    dict(ink=[241, 242, 242], halo=None),
    "valid":   dict(ink=[245], halo=None),
    "rocket":  dict(ink=[192, 194], halo=None),
    "ammo":    dict(ink=[12, 14, 17, 20], halo=None),
}


def L(cx, y, h, gap=1.0, wide=1.2):
    """一行字：中心 x、顶边 y、字高、字距、横向拉伸，单位是原版像素。"""
    return cx, y, h, gap, wide


# 贴图名: (风格, 擦除区 [(x, y, w, h, 颜色)], 各行位置)
SIGNS = {
    "SIGN01": ("sign", [(0, 0, 62, 8, PLATE)], [L(31, 0.25, 7.5, 5)]),
    "SIGN02": ("sign", [(0, 24, 64, 8, PLATE)], [L(32, 24.25, 7.5, 8)]),
    "SIGN03": ("sign", [(0, 0, 64, 8, PLATE), (0, 44, 64, 20, PLATE)], [L(32, 0.5, 8, 4), L(32, 48, 12, 3)]),
    "SIGN04": ("sign", [(0, 0, 64, 8, PLATE), (0, 53, 64, 11, PLATE)], [L(32, 0.5, 8, 6), L(32, 53, 10, 6)]),
    "SIGN05": ("sign", [(0, 24, 64, 8, PLATE)], [L(32, 24.25, 7.5, 8)]),
    "SIGN06": ("sign", [(0, 24, 64, 8, PLATE)], [L(32, 24.25, 7.5, 8)]),
    "SIGN07": ("sign", [(0, 24, 64, 8, PLATE)], [L(32, 24.25, 7.5, 8)]),
    "SIGN08": ("sign", [(5, 24, 85, 8, PLATE)], [L(48, 24.25, 7.5, 8)]),
    "SIGN09": ("sign", [(9, 24, 47, 8, PLATE)], [L(32, 24.25, 7.5, 3)]),
    "SIGN10": ("sign", [(21, 16, 3, 8, PLATE), (24, 15, 40, 9, PLATE), (0, 24, 64, 8, PLATE)], [L(44, 3, 12, 3), L(44, 17, 12, 3)]),
    "SIGN11": ("sign", [(17, 19, 7, 13, PLATE), (24, 9, 40, 23, PLATE)], [L(44, 9, 14, 3)]),
    "SIGN14": ("sign", [(0, 25, 64, 7, PLATE)], [L(32, 25, 6.5, 4)]),
    "SIGN15": ("sign", [(2, 43, 60, 21, PLATE)], [L(32, 43.5, 9.5, 5), L(32, 53.75, 9.5, 2)]),
    "SIGN16": ("sign", [(0, 42, 64, 22, PLATE)], [L(32, 42.5, 10, 3), L(32, 53.5, 10, 3)]),
    "SIGN17": ("sign", [(0, 38, 64, 21, PLATE)], [L(32, 41, 14, 3)]),
    "SIGN18": ("burnt", [(9, 0, 44, 7, BELOW), (17, 51, 33, 11, BELOW)], [L(32, 0.5, 9), L(32, 52, 10, 6)]),
    "SIGN19": ("sign", [(14, 1, 67, 9, PLATE), (14, 52, 67, 10, PLATE)], [L(48, 1.5, 9, 8), L(48, 52.5, 9, 8)]),
    "SIGN20": ("sign", [(0, 0, 64, 8, PLATE)], [L(32, 0.25, 7.5, 10)]),
    "SIGN21": ("sign", [(6, 41, 52, 10, PLATE)], [L(32, 41, 13, 6)]),
    "SIGN22": ("sign", [(10, 0, 44, 8, PLATE), (13, 54, 38, 9, PLATE)], [L(32, 0.5, 9), L(32, 52.5, 10, 6)]),
    "SIGN23": ("sign", [(0, 27, 64, 9, PLATE)], [L(32, 26.5, 10, 8)]),
    "SIGN24": ("sign", [(0, 52, 64, 9, PLATE)], [L(32, 51.5, 11, 4)]),
    "BANR10": ("cloth", [(26, 101, 72, 5, UPDOWN)], [L(62, 100, 10, 10)]),
    "GODSCRN1": ("confess", [(4, 115, 120, 7, UPDOWN)], [L(64, 114, 10, 2)]),
    "GODSCRN2": ("perish", [(4, 115, 120, 7, UPDOWN)], [L(64, 114, 10, 2)]),
    "SWEXIT01": ("exit", [(3, 14, 26, 9, 109)], [L(16, 14.25, 8.5, 2.5)]),
    "SWEXIT02": ("exitlit", [(3, 14, 26, 9, 90)], [L(16, 14.25, 8.5, 2.5)]),
    "SWIRON05": ("locked", [(6, 66, 20, 4, 73), (6, 65, 20, 1, 75), (6, 70, 20, 1, 74)], [L(16, 65.25, 5.5, 2)]),
    "SWIRON06": ("open", [(6, 65, 20, 6, 109)], [L(16, 65.25, 5.5, 2)]),
    "SWSIGN01": ("locked", [(6, 76, 20, 4, 73), (6, 75, 20, 1, 75), (6, 80, 20, 1, 74)], [L(16, 75.25, 5.5, 2)]),
    "SWSIGN02": ("open", [(6, 75, 20, 6, 109)], [L(16, 75.25, 5.5, 2)]),
    "SWFORC04": ("valid", [(12, 61, 18, 4, 242)], [L(21, 60.25, 5.5, 1.5)]),
    "ROKTA0": ("rocket", [(2, 17, 28, 3, 210)], [L(16, 16.25, 5, 3)]),
    "BBOXA0": ("ammo", [(2, 11, 20, 5, 54)], [L(12, 10.5, 5.5, 2)]),
}


def cross(a: np.ndarray) -> np.ndarray:
    """向上下左右各扩一格。"""
    p = np.pad(a, 1)
    return np.max([p[1:-1, 1:-1], p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]], axis=0)


def draw_line(canvas: np.ndarray, font, text: str, line: tuple, ink: list, halo, ring: int = 1) -> None:
    cx, y, h, gap, wide = line
    H = round(h * K)
    cells = []
    for ch in text:
        im = Image.new("L", (400, 400), 0)
        ImageDraw.Draw(im).text((100, 300), ch, font=font, fill=255, anchor="ls")
        # 字身框：基线上 0.85 em 到基线下 0.09 em，全角字左右各留 0.03 em
        full = ord(ch) > 0x2000
        w = font.getlength(ch)
        box = (100 + w * .03, 300 - 200 * .85, 100 + w * .97, 300 + 200 * .09)
        size = (max(1, round(H * wide * (w / 200 if full else w / 200))), H)
        cells.append(np.asarray(im.resize(size, Image.BOX, box=box)) >= 120)
    step = round(gap * K)
    total = sum(c.shape[1] for c in cells) + step * (len(cells) - 1)
    x, top = round(cx * K - total / 2), round(y * K)
    mask = np.zeros(canvas.shape, bool)
    for c in cells:
        x1, x2 = max(x, 0), min(x + c.shape[1], canvas.shape[1])
        y2 = min(top + H, canvas.shape[0])
        mask[top:y2, x1:x2] |= c[:y2 - top, x1 - x:x2 - x]
        x += c.shape[1] + step
    if halo is not None:
        # 圆角外圈
        grow = Image.fromarray(mask.astype(np.uint8) * 255)
        grow = np.asarray(grow.filter(ImageFilter.MaxFilter(3)))
        for _ in range(ring - 1):
            grow = cross(grow)
        canvas[grow > 0] = halo
    rows = np.clip((np.arange(canvas.shape[0]) - top) * len(ink) // H, 0, len(ink) - 1)
    canvas[mask] = np.asarray(ink)[np.broadcast_to(rows[:, None], mask.shape)[mask]]


def overlays(fonts):
    """逐张返回 (贴图名, 填补区, 左上角 x, y, 叠加图)；叠加图的值是调色板序号，0 表示不改，尺寸是原版的 K 倍。"""
    font = ImageFont.truetype(str(fonts / FONT), 200)
    font.set_variation_by_axes([700])
    texts = {r["texture"]: r["target"].split("|") for r in locale_data.read_tsv("signs.tsv")}
    if set(texts) != set(SIGNS):
        raise ValueError(f"signs.tsv 与布局不一致：{sorted(set(texts) ^ set(SIGNS))}")
    for name, (style, fills, lines) in SIGNS.items():
        w = 128 if name in ("SIGN08", "SIGN19", "BANR10") or name.startswith("GOD") else \
            64 if name.startswith("SIGN") else 32
        h = {"SIGN01": 8, "SIGN20": 8}.get(name, 128)
        if name in "SIGN02 SIGN05 SIGN06 SIGN07 SIGN08 SIGN09 SIGN10 SIGN11 SIGN14".split():
            h = 32
        elif name.startswith("SIGN") and h == 128:
            h = 64
        canvas = np.zeros((h * K, w * K), np.uint8)
        erase = []
        for x, y, fw, fh, color in fills:
            if color < 0:
                erase.append((x, y, fw, fh, -color))
                continue
            area = np.full((fh, fw), color or 201, np.uint8)
            if color == PLATE:
                speck = np.random.RandomState(len(name) + x * 7 + y).rand(fh, fw)
                area[speck < .02] = 202
                area[speck > .985] = 200
            canvas[y * K:(y + fh) * K, x * K:(x + fw) * K] = area.repeat(K, 0).repeat(K, 1)
        if len(texts[name]) != len(lines):
            raise ValueError(f"{name}: 译文有 {len(texts[name])} 行，布局是 {len(lines)} 行")
        for text, line in zip(texts[name], lines):
            draw_line(canvas, font, text, line, **STYLES[style])
        ys, xs = np.nonzero(canvas)
        # 对齐到原版像素
        x1, y1 = xs.min() // K, ys.min() // K
        x2, y2 = xs.max() // K + 1, ys.max() // K + 1
        yield name, erase, x1, y1, canvas[y1 * K:y2 * K, x1 * K:x2 * K]


def build(fonts) -> bytes:
    """文件头 12 字节，每张 28 字节，后面是填补区（5 个 uint16）和叠加图。"""
    items = list(overlays(fonts))
    head, body = b"", b""
    pos = 12 + 28 * len(items)
    for name, erase, x, y, a in items:
        rects = b"".join(struct.pack("<5H", *e) for e in erase)
        rects += b"\0" * (-len(rects) % 4)
        head += struct.pack("<8s4H3I", name.encode(), x, y, a.shape[1] // K, a.shape[0] // K,
                            len(erase), pos + len(body), pos + len(body) + len(rects))
        body += rects + a.tobytes()
        body += b"\0" * (-len(body) % 4)
    return struct.pack("<4sii", b"CNSG", len(items), K) + head + body


def apply(pixels: np.ndarray, erase: list, x: int, y: int, a: np.ndarray) -> np.ndarray:
    """与 cn_signs.c 相同的叠加，用来预览和测试。pixels 是调色板序号，-1 表示透明。"""
    src = pixels.copy()
    for ex, ey, ew, eh, mode in erase:
        for j in range(eh):
            up = mode == -UPDOWN and j < eh // 2
            src[ey + j, ex:ex + ew] = pixels[ey - 1 if up else ey + eh, ex:ex + ew]
    out = src.repeat(K, 0).repeat(K, 1)
    part = out[y * K:y * K + a.shape[0], x * K:x * K + a.shape[1]]
    part[a > 0] = a[a > 0]
    return out
