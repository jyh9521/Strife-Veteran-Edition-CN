"""标题画面和主菜单的中文 LOGO。

字形是手工排的多边形，质感按原 LOGO 的做法用程序生成：锈红底、金属包边、金色侧面。
生成的 CNLOGO 只有新画的像素；引擎读入原图后在内存中替换，见 cn_logo.c。
"""
import struct

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

SS = 2              # 按 1920x1080 画面的 2 倍绘制
FONT = "NotoSerifSC-VF.ttf"
BG = 7              # 标题画面的底色 (7, 7, 7)
PIXEL = 4.5, 5.4    # 原版 1 个像素在 1920x1080 画面上的宽和高
FILL, CLEAR = 0, 1  # 擦掉原 LOGO 的方式：填底色，或整张改成透明

# 标题画面上原 LOGO 的范围 (x, y, w, h)，x 从图中线算起；下面一块避开两家公司的标志
TITLE_AREAS = [(-160, 38, 320, 84), (-57, 122, 128, 10)]


def curve(p0, p1, p2, n=24):
    t = np.linspace(0, 1, n)[:, None]
    p0, p1, p2 = map(np.array, (p0, p1, p2))
    return ((1 - t) ** 2 * p0 + 2 * t * (1 - t) * p1 + t * t * p2).tolist()


# 每个字约 100 宽、130 高；True 是笔画，False 是挖空。“冲”的竖画做成朝下的双刃，对应原 LOGO 的 I 和 F
CHONG = [
    (True, [(-2, 12), (18, 5), (37, 31), (35, 43), (21, 45)]),
    (True, [(-3, 80), (2, 72), *curve((11, 72), (25, 59), (38, 44)), (40, 63),
            *curve((40, 63), (31, 86), (17, 101)), (7, 96)]),
    (True, [(37, 18), *curve((60, 20), (85, 20), (105, 17)), (114, 12), *curve((109, 26), (107, 50), (108, 68)),
            (95, 75), (93, 66), (56, 66), (55, 77), (42, 70), *curve((42, 70), (42, 40), (37, 18))]),
    (False, [(54, 31), (62, 31), (62, 53), (55, 53)]),
    (False, [(86, 31), (95, 31), (94, 53), (86, 53)]),
    (True, [(58, -4), (87, -10), (90, 3), (89, 112), (76, 131), (74.6, 126), (74.6, 60), (73, 60), (73, 139),
            (59, 116), (60, 3)]),
]
TU = [
    (True, [(41, -8), (59, -11), (66, 2), (63, 14), (45, 14)]),
    (True, [(4, 9), (50, 10), (97, 9), (110, 3), (106, 20), (98, 36), (85, 33), (88, 23), (19, 23),
            *curve((19, 23), (17, 36), (15, 42)), (1, 47), (-3, 37)]),
    (True, [(32, 24), (47, 24), *curve((47, 28), (41, 46), (18, 57)), (7, 51), *curve((7, 51), (29, 43), (32, 24))]),
    (True, [(57, 24), (71, 24), *curve((71, 28), (72, 35), (80, 40)), (74, 52), *curve((74, 52), (59, 45), (57, 24))]),
    (True, [(0, 65), (41, 66), (41, 53), (57, 49), (57, 66), (97, 65), (106, 60), (101, 79), (61, 80),
            *curve((61, 80), (72, 103), (109, 111)), (98, 128), *curve((98, 128), (64, 122), (51, 94)),
            *curve((51, 94), (41, 120), (5, 130)), (-4, 116), *curve((-4, 116), (33, 107), (40, 80)), (3, 79)]),
    (True, [(80, 46), (92, 42), (103, 53), (100, 61), (88, 61)]),
]


def ramp(stops, t):
    """按位置 t 在几种颜色之间渐变。"""
    xs = [s for s, _ in stops]
    return np.stack([np.interp(t, xs, [c[i] for _, c in stops]) for i in range(3)], -1)


def normals(field, ksize):
    gx, gy = cv2.Sobel(field, cv2.CV_32F, 1, 0, ksize=ksize), cv2.Sobel(field, cv2.CV_32F, 0, 1, ksize=ksize)
    length = np.hypot(gx, gy) + 1e-6
    return -gx / length, -gy / length


class Painter:
    def __init__(self):
        self.rng = np.random.default_rng(7)

    def noise(self, h, w, scale):
        out, amp = np.zeros((h, w), np.float32), 1
        for k in range(5):
            c = max(2, scale >> k)
            grid = self.rng.random((h // c + 2, w // c + 2)).astype(np.float32)
            out += amp * cv2.resize(grid, (w, h), interpolation=cv2.INTER_CUBIC)
            amp *= .55
        return (out - out.min()) / (out.max() - out.min())

    def machine(self):
        """破损处露出的灰色机械：竖管、横杆和铆钉。"""
        rng, h, w = self.rng, 260 * SS, 200 * SS
        a = np.full((h, w), 70., np.float32)
        x = 0
        while x < w:
            k, v = int(rng.integers(5, 16)) * SS, rng.uniform(45, 105)
            t = np.linspace(-1, 1, k)
            a[:, x:x + k] = (v * (1.15 - .75 * t * t))[:w - x]
            x += k
        for _ in range(26):
            y, k = int(rng.integers(0, h - 14 * SS)), int(rng.integers(3, 8)) * SS
            x, n = int(rng.integers(0, w - 50 * SS)), int(rng.integers(20, 50)) * SS
            t = np.linspace(-1, 1, k)[:, None]
            a[y:y + k, x:x + n] = rng.uniform(70, 130) * (1.1 - .7 * t * t)
        for _ in range(60):
            cv2.circle(a, (int(rng.integers(0, w)), int(rng.integers(0, h))), 2 * SS, float(rng.uniform(110, 150)), -1)
        return np.stack([a, a, a * 1.02], -1)

    def draw(self, W, H, left, top, sx, sy, rim, depth, vanish, machine, glyphs=(CHONG, TU)):
        """画“冲突”两个字，返回 RGB 和不透明度。"""
        im = Image.new("L", (W, H), 0)
        d = ImageDraw.Draw(im)
        for k, glyph in enumerate(glyphs):
            for solid, pts in glyph:
                d.polygon([(left + (x + k * 113) * sx, top + y * sy) for x, y in pts], fill=255 if solid else 0)
        mask = (np.array(im) > 127).astype(np.uint8)
        yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
        rgb, alpha = np.zeros((H, W, 3), np.float32), np.zeros((H, W), np.float32)
        y0, y1 = np.nonzero(mask)[0][[0, -1]]

        # 侧面：朝消失点缩小，由远到近叠很多层；朝下的面是金色，其余是深褐色
        nx, ny = normals(cv2.GaussianBlur(mask.astype(np.float32), (0, 0), 3 * SS), 3)
        down, patchy, layers = np.clip(ny, 0, 1), self.noise(H, W, 90 * SS), 46
        for i in range(layers, 0, -1):
            t = i / layers
            s = 1 - depth * t
            m = np.float32([[s, 0, vanish[0] * (1 - s)], [0, s, vanish[1] * (1 - s)]])
            here = cv2.warpAffine(mask, m, (W, H), flags=cv2.INTER_NEAREST) > 0
            under, across = cv2.warpAffine(down, m, (W, H)), cv2.warpAffine(nx, m, (W, H))
            gold = ramp([(0, (38, 26, 24)), (.35, (66, 46, 42)), (.62, (120, 62, 18)), (.8, (190, 130, 8)),
                         (1, (236, 206, 0))], np.clip(under + (patchy - .5) * .55, 0, 1))
            side = ramp([(0, (34, 22, 22)), (1, (92, 70, 60))], np.clip(.35 + .5 * np.abs(across) - .35 * t, 0, 1))
            w = np.clip((under - .45) / .25, 0, 1)[..., None]
            color = (side * (1 - w) + gold * w) * (.32 if .30 < t < .42 else 1) * (1.05 - .45 * t)
            rgb[here], alpha[here] = color[here], 1

        # 正面：到边缘的距离决定是包边还是锈红底
        dist = cv2.distanceTransform(mask, cv2.DIST_L2, 5)
        nx, ny = normals(cv2.GaussianBlur(dist, (0, 0), 1.2 * SS), 5)
        light, big = -.62 * nx - .72 * ny, self.noise(H, W, 160 * SS)
        edge = ramp([(0, (58, 42, 38)), (.35, (104, 84, 70)), (.6, (146, 122, 102)), (.8, (190, 172, 132)),
                     (1, (224, 214, 176))], np.clip(.5 + .42 * light + (big - .5) * .5, 0, 1))
        u = np.clip(dist / rim, 0, 1.5)
        edge *= np.where(u < .62, 1, np.clip(1 - (u - .62) * 1.7, .35, 1))[..., None]
        edge *= np.where(dist < 1.6 * SS, .62, 1)[..., None]
        fine, coarse = self.noise(H, W, 14 * SS), self.noise(H, W, 70 * SS)
        rust = ramp([(0, (74, 30, 24)), (.45, (116, 54, 42)), (.75, (142, 74, 58)), (1, (160, 92, 72))],
                    np.clip(.5 * coarse + .5 * fine, 0, 1))
        low = np.clip((yy - (y0 + .42 * (y1 - y0))) / (.5 * (y1 - y0)), -.6, .8)
        hole = self.noise(H, W, 64 * SS) + .26 * low > .71
        rag = cv2.distanceTransform(hole.astype(np.uint8), cv2.DIST_L2, 5)
        metal = machine[yy.astype(int) % machine.shape[0], xx.astype(int) % machine.shape[1]]
        face = np.where(hole[..., None], metal * np.clip(.35 + rag / (7 * SS), 0, 1)[..., None], rust)
        inner = np.clip((dist - rim) / (5 * SS), 0, 1)
        face = face * np.where(light > 0, .45 + .55 * inner, .8 + .2 * inner)[..., None]
        front = np.where((dist > rim)[..., None], face, edge)
        rgb[mask > 0], alpha[mask > 0] = front[mask > 0], 1
        return np.clip(rgb, 0, 255), alpha


def subtitle(W, H, fonts):
    """“老兵版”三个字，颜色和旁边的公司标志一致。"""
    font = ImageFont.truetype(str(fonts / FONT), 118 * SS)
    font.set_variation_by_axes([900])
    im = Image.new("L", (W, H), 0)
    ImageDraw.Draw(im).text((838 * SS, 646 * SS), "老兵版", font=font, fill=255)
    _, top, _, bottom = im.getbbox()
    mask = np.array(im)
    t = np.clip((np.mgrid[0:H, 0:W][0] - top) / (bottom - top), 0, 1)
    color = ramp([(0, (206, 196, 150)), (.55, (178, 164, 120)), (1, (140, 122, 86))], t)
    halo = cv2.GaussianBlur(cv2.dilate(mask, np.ones((9 * SS // 2,) * 2, np.uint8)), (0, 0), 1.5 * SS)
    a = mask[..., None] / 255
    return color * a + np.array([44, 40, 18]) * (1 - a), np.maximum(halo, mask) / 255


def shrink(rgb, alpha, w, h):
    """缩到原版像素，返回预乘的颜色和不透明度。"""
    return (cv2.resize(rgb * alpha[..., None], (w, h), interpolation=cv2.INTER_AREA),
            cv2.resize(alpha, (w, h), interpolation=cv2.INTER_AREA))


def large(fonts, painter):
    """标题画面用的大 LOGO，画布是整个画面。"""
    W, H = 1920 * SS, 1080 * SS
    rgb, alpha = painter.draw(W, H, 372 * SS, 232 * SS, 5.5 * SS, 2.98 * SS, 14.5 * SS, .1,
                              (960 * SS, 600 * SS), painter.machine())
    text, cover = subtitle(W, H, fonts)
    return rgb * (1 - cover[..., None]) + text * cover[..., None], np.maximum(alpha, cover)


def overlays(fonts):
    """返回 (图块名, 擦除方式, 擦除区, x, y, RGBA)；x 从图中线算起，A 为 0 表示不改。"""
    painter = Painter()
    w = round(1920 / PIXEL[0])
    rgb, a = shrink(*large(fonts, painter), w, 200)
    rgb, on = rgb + BG * (1 - a[..., None]), a > .04
    ys, xs = np.nonzero(on)
    y1, y2, x1, x2 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    title = np.dstack([rgb, on * 255.])[y1:y2, x1:x2]

    # 主菜单的图只有 155x45，只放“冲突”，包边加粗，外面描一圈深色
    w, h = 155, 45
    W, H = int(w * PIXEL[0] * 4), int(h * PIXEL[1] * 4)
    rgb, a = painter.draw(W, H, int(W * .03), int(H * .09), W * .94 / 222, H * .875 / 149, 46, .11,
                          (W / 2, H * .8), painter.machine()[::2, ::2])
    rgb[a == 0] = 18
    rgb, a = shrink(rgb, np.maximum(a, cv2.dilate(a, np.ones((23, 23), np.uint8))), w, h)
    menu = np.dstack([rgb / np.maximum(a, .01)[..., None], (a >= .5) * 255.])

    def pack(img):
        return np.clip(np.rint(img), 0, 255).astype(np.uint8)
    return [("TITLEPIC", FILL, TITLE_AREAS, int(x1) - round(1920 / PIXEL[0]) // 2, int(y1), pack(title)),
            ("M_STRIFE", CLEAR, [], -(w // 2), 0, pack(menu))]


def build(fonts) -> bytes:
    """文件头 8 字节，每张 28 字节，后面是擦除区（4 个 int16）和 RGBA 像素。"""
    items = overlays(fonts)
    head, body = b"", b""
    pos = 8 + 28 * len(items)
    for name, mode, areas, x, y, img in items:
        rects = b"".join(struct.pack("<4h", *r) for r in areas)
        head += struct.pack("<8s6hII", name.encode(), x, y, img.shape[1], img.shape[0], mode, len(areas),
                            pos + len(body), pos + len(body) + len(rects))
        body += rects + img.tobytes()
    return struct.pack("<4si", b"CNLG", len(items)) + head + body
