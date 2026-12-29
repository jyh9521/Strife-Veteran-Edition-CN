"""场景贴图上的文字：招牌、出口牌、门锁等。

译文在 locales/zh-CN/signs.tsv，这里决定擦掉哪里、写在哪里、用什么颜色。
生成的 CNSIGNS 只有新画的字，不含原版图片；引擎读入原版贴图后在内存中叠加，见 cn_signs.c。
"""
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import locale_data

K = 4            # 贴图放大倍数
BIG = 2          # 大字的点阵：每个原版像素 2 格，小字用 K 格
# 擦除区的特殊颜色
PLATE = 0        # 招牌底板：底色加零星杂点
UPDOWN = -1      # 用同一列上下最近的原版像素填补
BELOW = -2       # 只用下方的像素
FONT = "NotoSansSC-VF.ttf"

# 颜色都是游戏调色板的序号，取自原图：字的颜色从上到下排列，halo 是外圈
STYLES = {
    "sign":    dict(ink=[223], halo=204, ring=3),
    "burnt":   dict(ink=[223], halo=204, ring=3),
    "cloth":   dict(ink=[71, 70, 69, 68, 67], halo=31),
    "confess": dict(ink=[224], halo=102),
    "perish":  dict(ink=[236], halo=104),
    "exit":    dict(ink=[242, 241, 241, 242], halo=246),
    "exitlit": dict(ink=[226, 224, 224, 226], halo=234),
    "locked":  dict(ink=[235, 236, 236], halo=None),
    "open":    dict(ink=[241, 242, 242], halo=None),
    "valid":   dict(ink=[242], halo=None),
    "rocket":  dict(ink=[192, 194], halo=None),
    "ammo":    dict(ink=[12, 14, 17, 20], halo=None),
}


def L(cx, y, h, gap=1.0, wide=1.2, grain=K):
    """一行字：中心 x、顶边 y、字高、字距、横向拉伸，单位是原版像素；grain 是点阵密度。"""
    return cx, y, h, gap, wide, grain


# 店铺招牌的字大小一致；SIGN18 是 SIGN22 烧焦后的样子，字的位置相同
SHOP = L(32, 25.25, 5.5, 8)
TOWN_HALL = [L(32, 1.75, 7), L(32, 54.25, 7, 6)]

# 贴图名: (风格, 擦除区 [(x, y, w, h, 颜色)], 各行位置)
SIGNS = {
    "SIGN01": ("sign", [(0, 0, 62, 7, PLATE)], [L(31, 0.75, 5.5, 5)]),
    "SIGN02": ("sign", [(0, 24, 64, 8, PLATE)], [SHOP]),
    "SIGN03": ("sign", [(0, 0, 64, 10, PLATE), (0, 44, 64, 20, PLATE)], [L(32, 2, 7.5, 4), L(32, 48, 12, 3, grain=BIG)]),
    "SIGN04": ("sign", [(0, 0, 64, 9, PLATE), (0, 53, 64, 11, PLATE)], [L(32, 1.75, 6.75, 6), L(32, 53, 10, 6, grain=BIG)]),
    "SIGN05": ("sign", [(0, 24, 64, 8, PLATE)], [SHOP]),
    "SIGN06": ("sign", [(0, 24, 64, 8, PLATE)], [SHOP]),
    "SIGN07": ("sign", [(0, 24, 64, 8, PLATE)], [SHOP]),
    "SIGN08": ("sign", [(5, 25, 85, 7, PLATE)], [L(48, *SHOP[1:])]),
    "SIGN09": ("sign", [(9, 24, 47, 8, PLATE)], [L(32, 25.25, 5.5, 4)]),
    "SIGN10": ("sign", [(21, 16, 3, 8, PLATE), (24, 15, 40, 9, PLATE), (0, 24, 64, 8, PLATE)], [L(44, 3, 12, 3, grain=BIG), L(44, 17, 12, 3, grain=BIG)]),
    "SIGN11": ("sign", [(17, 19, 7, 13, PLATE), (24, 9, 40, 23, PLATE)], [L(44, 9, 14, 3, grain=BIG)]),
    "SIGN14": ("sign", [(0, 25, 64, 7, PLATE)], [L(32, 25.75, 5.5, 5)]),
    "SIGN15": ("sign", [(2, 43, 60, 21, PLATE)], [L(32, 45, 7.5, 5), L(32, 54.5, 7.5, 2)]),
    "SIGN16": ("sign", [(0, 42, 64, 22, PLATE)], [L(32, 45.5, 7.5, 1, 1.05)]),  # 关卡里下半截被墙挡住
    "SIGN17": ("sign", [(0, 38, 64, 21, PLATE)], [L(32, 41, 14, 3, grain=BIG)]),
    "SIGN18": ("burnt", [(13, 0, 24, 7, PLATE), (19, 53, 31, 9, PLATE)], TOWN_HALL),
    "SIGN19": ("sign", [(14, 1, 67, 9, PLATE), (14, 52, 67, 10, PLATE)], [L(48, 1.5, 9, 8, grain=BIG), L(48, 52.5, 9, 8, grain=BIG)]),
    "SIGN20": ("sign", [(0, 0, 64, 8, PLATE)], [L(32, 1, 5.5, 8)]),
    "SIGN21": ("sign", [(6, 41, 52, 10, PLATE)], [L(32, 41, 13, 6, grain=BIG)]),
    "SIGN22": ("sign", [(10, 0, 44, 8, PLATE), (13, 54, 38, 9, PLATE)], TOWN_HALL),
    "SIGN23": ("sign", [(0, 27, 64, 9, PLATE)], [L(32, 28.25, 7, 8)]),
    "SIGN24": ("sign", [(0, 52, 64, 9, PLATE)], [L(32, 51.5, 11, 4, grain=BIG)]),
    "BANR10": ("cloth", [(26, 101, 72, 5, UPDOWN)], [L(62, 100, 10, 10, grain=BIG)]),
    "GODSCRN1": ("confess", [(4, 115, 120, 7, UPDOWN)], [L(64, 115.25, 6.5, 2)]),
    "GODSCRN2": ("perish", [(4, 115, 120, 7, UPDOWN)], [L(64, 115.25, 6.5, 2)]),
    "SWEXIT01": ("exit", [(3, 14, 26, 9, 109)], [L(16, 15.25, 6.5, 3)]),
    "SWEXIT02": ("exitlit", [(3, 14, 26, 9, 90)], [L(16, 15.25, 6.5, 3)]),
    "SWIRON05": ("locked", [(6, 66, 20, 4, 73), (6, 65, 20, 1, 75), (6, 70, 20, 1, 74)], [L(16, 65.75, 4.5, 2)]),
    "SWIRON06": ("open", [(6, 65, 20, 6, 109)], [L(16, 65.75, 4.5, 2)]),
    "SWSIGN01": ("locked", [(6, 76, 20, 4, 73), (6, 75, 20, 1, 75), (6, 80, 20, 1, 74)], [L(16, 75.75, 4.5, 2)]),
    "SWSIGN02": ("open", [(6, 75, 20, 6, 109)], [L(16, 75.75, 4.5, 2)]),
    "SWFORC04": ("valid", [(12, 61, 18, 4, 245)], [L(21, 61.25, 3.5, 2)]),
    "ROKTA0": ("rocket", [(2, 17, 28, 3, 210)], [L(16, 16.25, 3.5, 3)]),
    "BBOXA0": ("ammo", [(2, 11, 20, 5, 54)], [L(12, 11, 4, 3)]),
}


def cross(a: np.ndarray) -> np.ndarray:
    """向上下左右各扩一格。"""
    p = np.pad(a, 1)
    return np.max([p[1:-1, 1:-1], p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]], axis=0)


def draw_line(canvas: np.ndarray, font, text: str, line: tuple, ink: list, halo, ring: int = 1) -> None:
    cx, y, h, gap, wide, k = line
    if k != K:  # 粗点阵先单独画，再放大贴上
        part = np.zeros((canvas.shape[0] * k // K, canvas.shape[1] * k // K), np.uint8)
        paint(part, font, text, line, ink, halo, max(1, ring * k // K + (ring * k % K > 0)))
        part = part.repeat(K // k, 0).repeat(K // k, 1)
        canvas[part > 0] = part[part > 0]
    else:
        paint(canvas, font, text, line, ink, halo, ring)


def paint(canvas: np.ndarray, font, text: str, line: tuple, ink: list, halo, ring: int) -> None:
    cx, y, h, gap, wide, k = line
    H = round(h * k)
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
    step = round(gap * k)
    total = sum(c.shape[1] for c in cells) + step * (len(cells) - 1)
    x, top = round(cx * k - total / 2), round(y * k)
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


# 烧焦招牌上的焦痕：(x, y, w, h, 各控制点 (x, 深浅))，深浅 0 是没烧到，1 是全黑
SCORCH = {"SIGN18": [(13, 0, 26, 11, [(13, .15), (24, .24), (28, .38), (31, .8), (34, 1), (37, 1.1)]),
                     (17, 51, 33, 13, [(17, 1.1), (21, 1), (25, .82), (30, .85), (35, .85), (38, .5), (41, .25), (50, .18)])]}


def scorch(canvas: np.ndarray, x: int, y: int, w: int, h: int, stops: list) -> None:
    """在写好的字上面盖一层焦痕，只会变暗。每格是一个原版像素，和原图的焦痕一样粗。"""
    noise = Image.fromarray(np.random.RandomState(4).randint(0, 256, (h + 8, w + 8), np.uint8))
    noise = np.asarray(noise.filter(ImageFilter.GaussianBlur(1)), float)[4:-4, 4:-4]
    noise = (noise - noise.mean()) / noise.std()
    depth = np.interp(np.arange(w) + x, [p for p, _ in stops], [d for _, d in stops])[None] + noise * .16
    burn = np.clip(199 + depth * 24, 0, 223).astype(np.uint8).repeat(K, 0).repeat(K, 1)
    part = canvas[y * K:(y + h) * K, x * K:(x + w) * K]
    part[part > 0] = np.maximum(part, burn)[part > 0]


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
        for area in SCORCH.get(name, []):
            scorch(canvas, *area)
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
