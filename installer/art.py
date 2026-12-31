"""安装器的界面图片。全部由程序绘制，不含原版游戏的素材。

界面按 960x600 设计，图片是 2 倍大小。
"""
import sys
from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_wad  # noqa: E402
import logo  # noqa: E402

W, H = 1920, 1200
PANEL = 250, 596, 1420, 216     # 信息面板：x, y, 宽, 高
RING = 960, 1010, 470           # 背后的铜环：圆心和半径
PX = 2                          # 点阵字的像素块

# 菜单字从上到下的颜色：暗红渐变，浅褐描边
FILL = [(0, (143, 19, 17)), (.45, (92, 5, 5)), (1, (30, 0, 0))]
EDGE = [(0, (107, 87, 71)), (.5, (140, 122, 97)), (1, (170, 157, 121))]
GOLD = [(0, (248, 222, 96)), (1, (206, 142, 16))]
DIM = [(0, (112, 104, 96)), (1, (66, 60, 56))]

MENU = {"install": "安装汉化", "update": "更新汉化", "play": "开始游戏",
        "restore": "还原原版", "folder": "更改目录", "quit": "退出"}


def light(height, strength):
    """把高度图照亮，光从左上来。"""
    height = height.astype(np.float32)
    gx = cv2.Sobel(height, cv2.CV_32F, 1, 0, ksize=3)
    gy = cv2.Sobel(height, cv2.CV_32F, 0, 1, ksize=3)
    return np.clip(1 - strength * (gx * .6 + gy * .8), .15, 2.2)


def stone(p):
    """墨绿色的岩壁：不规则石块，之间是裂缝。"""
    rng = np.random.default_rng(11)
    pts = np.stack([rng.uniform(-100, W + 100, 90), rng.uniform(-100, H + 100, 90)], 1)
    warp = 70
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    xx = xx + (p.noise(H, W, 160) - .5) * warp * 2
    yy = yy + (p.noise(H, W, 160) - .5) * warp * 2
    near = np.full((H, W), 1e9, np.float32)
    second = near.copy()
    owner = np.zeros((H, W), int)
    for i, (x, y) in enumerate(pts):
        d = np.hypot(xx - x, (yy - y) * 1.35)
        closer = d < near
        second = np.where(closer, near, np.minimum(second, d))
        near = np.where(closer, d, near)
        owner[closer] = i
    crack = np.clip((second - near) / 16, 0, 1)
    height = crack * 5 + p.noise(H, W, 60) * 9 + p.noise(H, W, 12) * 2.2
    shade = light(cv2.GaussianBlur(height, (0, 0), 1), .32) * rng.uniform(.75, 1.15, len(pts))[owner] * (.35 + .65 * crack)
    tint = logo.ramp([(0, (18, 40, 36)), (.5, (30, 62, 54)), (1, (48, 78, 62))], p.noise(H, W, 220))
    return tint * shade[..., None]


def ring(p, img):
    """铜环和外面的锈铁齿轮。"""
    cx, cy, r = RING
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    d, ang = np.hypot(xx - cx, yy - cy), np.arctan2(yy - cy, xx - cx)
    grain, big = p.noise(H, W, 14), p.noise(H, W, 90)
    # 朝左上的一侧亮
    side = -(np.cos(ang) * .55 + np.sin(ang) * .83)

    # 齿轮
    teeth = np.clip(np.sin(ang * 14 + .4) * 6 + .5, 0, 1)
    outer = r + 34 + teeth * 40
    gear = (d < outer) & (d > r - 10)
    rust = logo.ramp([(0, (40, 22, 14)), (.5, (92, 48, 24)), (1, (138, 78, 38))], grain * .5 + big * .5)
    edge = np.clip((outer - d) / 12, 0, 1)
    shade = .55 + .3 * side + .5 * (1 - edge) * np.sign(side)
    shadow = cv2.GaussianBlur(gear.astype(np.float32), (0, 0), 22)
    img *= (1 - .75 * shadow)[..., None]
    img[gear] = (rust * np.clip(shade, .15, 1.5)[..., None])[gear]

    # 两道铜环
    for radius, half in ((r - 14, 26), (r - 78, 14)):
        t = (d - radius) / half
        on = np.abs(t) < 1
        bulge = np.sqrt(np.clip(1 - t * t, 0, 1))
        lit = np.clip(.18 + .5 * bulge + .5 * t * side + .25 * np.abs(np.cos(ang * 2 + .6)) ** 8 + (grain - .5) * .25, 0, 1)
        brass = logo.ramp([(0, (22, 12, 4)), (.4, (104, 60, 12)), (.7, (160, 102, 22)), (.92, (216, 172, 76)),
                           (1, (246, 222, 150))], lit)
        img[on] = brass[on]
    # 环内压暗，菜单文字才看得清
    img *= np.where(d < r - 92, .30 + .25 * np.clip(d / r, 0, 1), 1)[..., None]
    # 铆钉
    for k in range(28):
        a = k * np.pi / 14 + .11
        x, y = cx + np.cos(a) * (r + 24), cy + np.sin(a) * (r + 24)
        if -10 < y < H + 10:
            dd = np.hypot(xx - x, yy - y)
            lit = np.clip(.75 - ((xx - x) * .5 + (yy - y) * .8) / 14, .1, 1.3)
            on = dd < 9
            img[on] = (np.array([150, 118, 84]) * lit[..., None])[on]
    return img


def metal(p, h, w, base=(150, 148, 144)):
    n = p.noise(h, w, 24)
    return np.array(base) * (.75 + .4 * n)[..., None]


def panel(p, img):
    """仿状态屏：绿色荧光面板，两边是红褐色立柱和铁帽。"""
    x, y, w, h = PANEL
    area = img[y:y + h, x:x + w]
    scan = 1 - .10 * (np.arange(h) % 6 < 2)[:, None, None]
    yy, xx = np.mgrid[0:h, 0:w]
    glow = 1 - .35 * np.hypot((xx - w / 2) / (w / 2), (yy - h / 2) / (h / 2)) ** 2
    green = np.array([52, 78, 44]) * glow[..., None] * scan
    img[y:y + h, x:x + w] = area * .18 + green * .82
    for left in (True, False):
        cw = 44
        px = x - cw if left else x + w
        t = np.linspace(-1, 1, cw)
        col = metal(p, h + 60, cw, (142, 58, 40)) * (1.2 - .85 * np.abs(t + .25) ** 1.5)[None, :, None]
        for cap in (0, h + 60 - 30):
            c = metal(p, 30, cw) * (1.15 - .7 * np.abs(t + .2) ** 1.5)[None, :, None]
            c[0:3] *= 1.35
            c[-3:] *= .45
            col[cap:cap + 30] = c
        img[y - 30:y + h + 30, px:px + cw] = col
    for yy0 in (y - 8, y + h):
        bar = metal(p, 8, w) * np.linspace(1.2, .5, 8)[:, None, None]
        img[yy0:yy0 + 8, x:x + w] = bar
    return img


def background(p):
    img = stone(p)
    img = ring(p, img)
    yy, xx = np.mgrid[0:H, 0:W]
    img *= np.clip(1.15 - .85 * np.hypot((xx - W / 2) / (W * .62), (yy - H * .55) / (H * .72)) ** 2, .12, 1)[..., None]
    img *= np.interp(yy, [0, 360, 620], [.38, .5, 1])[..., None]   # LOGO 后面压暗
    img = panel(p, img)
    # 外框
    for i in range(6):
        c = (96, 78, 58) if i in (1, 2, 3) else (14, 10, 8)
        img[i], img[H - 1 - i], img[:, i], img[:, W - 1 - i] = c, c, c, c
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))


def shade(planes, stops):
    """把描边各层叠成带颜色的 RGBA；stops 由内到外。"""
    h, w = planes[0].shape
    ys = np.nonzero(planes[0].max(1))[0]
    t = np.clip((np.arange(h) - ys[0]) / max(1, ys[-1] - ys[0]), 0, 1)
    out = np.zeros((h, w, 4), np.float32)
    for pl, st in list(zip(planes, stops))[::-1]:
        color = np.repeat(logo.ramp(st, t)[:, None], w, 1)
        a = pl[..., None] / 255.
        out[..., :3] = out[..., :3] * (1 - a) + color * a
        out[..., 3] = np.maximum(out[..., 3], pl)
    return Image.fromarray(out.astype(np.uint8), "RGBA")


def big_text(fonts, text, size, stops, gap=4):
    """菜单里的点阵大字。"""
    ss = build_wad.SS
    font = ImageFont.truetype(str(fonts / "NotoSansSC-VF.ttf"), size * ss)
    font.set_variation_by_axes([780])
    ascent, _ = font.getmetrics()
    base = round(size * .88) * ss
    cells, x = [], 0
    for ch in text:
        planes, pad = build_wad.block_planes(font, ch, base, ascent, size, 1.0, (0, 3 if size > 40 else 2, 6 if size > 40 else 4), PX)
        cells.append((x, planes))
        x += round((font.getlength(ch) / ss + gap) / PX) * PX
    h, w = cells[0][1][0].shape[0], x + cells[-1][1][0].shape[1]
    total = [np.zeros((h, w), np.uint8) for _ in range(3)]
    for x, planes in cells:
        for t, pl in zip(total, planes):
            part = t[:pl.shape[0], x:x + pl.shape[1]]
            np.maximum(part, pl[:part.shape[0]], out=part)
    im = shade(total, stops)
    return im.crop(im.getchannel("A").getbbox())


def flame(k):
    """菜单光标：铁环上的一团火，共 4 帧。"""
    n = 24
    a = np.zeros((n + 10, n, 4), np.uint8)
    yy, xx = np.mgrid[0:n + 10, 0:n].astype(float)
    cx, cy = n / 2 - .5, n + 1.5
    # 火焰：三个火苗，每帧摆动
    heat = np.zeros_like(xx)
    for j, (ox, top, wide) in enumerate(((-5, 11, 3.2), (0, 1, 4.6), (5, 8, 3.2))):
        top = top + [0, 2, 1, 3][(k + j) % 4]
        t = np.clip((yy - top) / (cy - 5 - top), 0, 1)
        sway = np.sin(t * 5 + k * 1.57 + j) * 1.3 * (1 - t)
        half = wide * np.sin(np.clip(t, 0, 1) * np.pi * .62) ** .9
        heat = np.maximum(heat, np.where((yy >= top) & (yy < cy - 3), half - np.abs(xx - cx - ox * (.35 + .65 * t) - sway) + .4, 0))
    for level, c in ((.0, (170, 60, 0)), (.9, (226, 130, 0)), (2., (250, 208, 40)), (3.4, (255, 250, 190))):
        a[heat > level] = (*c, 255)
    d = np.hypot(xx - cx, yy - cy)
    ringpx = np.abs(d - 5.5) < 1.9
    lit = np.clip(.75 - ((xx - cx) * .5 + (yy - cy) * .8) / 9, .25, 1.3)
    a[ringpx] = np.dstack([np.clip(np.array([172, 116, 40]) * lit[..., None], 0, 255), np.full(xx.shape, 255.)]).astype(np.uint8)[ringpx]
    im = Image.fromarray(a, "RGBA")
    return im.resize((im.width * 3, im.height * 3), Image.NEAREST)


def plate(p, fonts, text, hot):
    """左右下角的铁牌按钮。"""
    w, h = 300, 76
    a = metal(p, h, w, (150, 100, 70) if hot else (104, 92, 82))
    yy, xx = np.mgrid[0:h, 0:w]
    edge = np.minimum(np.minimum(xx, w - 1 - xx), np.minimum(yy, h - 1 - yy))
    lt = np.minimum(xx, yy) < np.minimum(w - 1 - xx, h - 1 - yy)
    a *= np.where(edge < 5, np.where(lt, 1.6, .45), .62)[..., None]
    for x in (18, w - 19):
        d = np.hypot(xx - x, yy - h / 2)
        a[d < 6] = (np.array([190, 170, 140]) * np.clip(1 - (yy - h / 2 + xx - x) / 12, .3, 1.4)[..., None])[d < 6]
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).convert("RGBA")
    t = big_text(fonts, text, 36, [GOLD if not hot else [(0, (255, 246, 190)), (1, (250, 200, 60))], [(0, (24, 14, 8))] * 2, [(0, (24, 14, 8))] * 2], 3)
    im.alpha_composite(t, ((w - t.width) // 2, (h - t.height) // 2))
    return im


def window_button(kind, hot):
    im = Image.new("RGBA", (56, 56), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle((4, 4, 51, 51), fill=(96, 26, 16, 255) if hot else (34, 28, 24, 255), outline=(150, 124, 92, 255), width=3)
    c = (250, 214, 96, 255) if hot else (190, 166, 130, 255)
    if kind == "close":
        for i in range(8):
            for y, x in ((16 + i * 3, 16 + i * 3), (16 + i * 3, 37 - i * 3)):
                d.rectangle((x, y, x + 5, y + 2), fill=c)
    else:
        d.rectangle((16, 34, 39, 38), fill=c)
    return im


def bar(p, full):
    """进度条：空槽和填满的样子。"""
    w, h = 1300, 28
    if full:
        t = np.linspace(-1, 1, h)
        a = logo.ramp([(0, (90, 50, 0)), (.5, (214, 150, 20)), (.8, (250, 214, 80)), (1, (255, 244, 170))], np.clip(1 - np.abs(t + .3), 0, 1))
        a = np.repeat(a[:, None], w, 1) * (.85 + .15 * p.noise(h, w, 20))[..., None]
    else:
        a = np.full((h, w, 3), 14.)
        a[:3], a[-3:] = (6, 10, 4), (96, 116, 78)
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


def icon(fonts):
    """“冲”字图标。"""
    size = 256
    p = logo.Painter()
    rgb, a = p.draw(1024, 1024, 150, 118, 6.6, 5.7, 34, .10, (512, 640), p.machine(), (logo.CHONG,))
    rgb, a = logo.shrink(rgb, a, size, size)
    img = np.dstack([rgb / np.maximum(a, .01)[..., None], a * 255])
    base = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(base)
    d.rounded_rectangle((6, 6, 249, 249), 34, fill=(18, 34, 30, 255), outline=(150, 104, 40, 255), width=8)
    glyph = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGBA")
    base.alpha_composite(glyph)
    return base


def build(fonts: Path, out: Path, title: str, version: str):
    """画出全部图片，返回 {资源名: 文件}。"""
    out.mkdir(parents=True, exist_ok=True)
    p = logo.Painter()
    bg = background(p).convert("RGBA")

    rgb, a = logo.large(fonts, logo.Painter())
    ys, xs = np.nonzero(a > .02)
    box = slice(ys.min(), ys.max() + 1), slice(xs.min(), xs.max() + 1)
    rgb, a = rgb[box], a[box]
    w = 800
    rgb, a = logo.shrink(rgb, a, w, round(w * a.shape[0] / a.shape[1]))
    mark = Image.fromarray(np.dstack([np.clip(rgb / np.maximum(a, .01)[..., None], 0, 255), a * 255]).astype(np.uint8), "RGBA")
    x, y = (W - w) // 2, 34
    glow = np.zeros((H, W), np.float32)
    glow[y:y + mark.height, x:x + w] = a
    glow = cv2.GaussianBlur(glow, (0, 0), 60)
    b = np.asarray(bg, np.float32).copy()
    b[..., :3] += glow[..., None] * np.array([70, 32, 6])
    bg = Image.fromarray(np.clip(b, 0, 255).astype(np.uint8), "RGBA")
    bg.alpha_composite(mark, (x, y))
    dark = [(0, (19, 11, 11))]
    head = big_text(fonts, title, 57, [GOLD, dark, dark], 2)
    bg.alpha_composite(head, ((W - head.width) // 2, 34 + mark.height + 22))
    ver = big_text(fonts, "版本 " + version, 33, [[(0, (196, 188, 160))], dark, dark], 1)
    bg.alpha_composite(ver, (46, 40))

    images = {"BG": bg.convert("RGB")}
    for key, text in MENU.items():
        images["M_" + key.upper()] = big_text(fonts, text, 60, [FILL, EDGE, dark])
        images["H_" + key.upper()] = big_text(fonts, text, 60, [[(0, (226, 52, 30)), (.5, (170, 18, 12)), (1, (92, 4, 4))], [(0, (196, 168, 120)), (1, (246, 222, 158))], dark])
        images["D_" + key.upper()] = big_text(fonts, text, 60, [[(0, (44, 38, 36))], DIM, dark])
    for k in range(4):
        images[f"FLAME{k}"] = flame(k)
    for key, text in (("BLOG", "作者博客"), ("BILI", "哔哩哔哩")):
        images[key], images[key + "_H"] = plate(p, fonts, text, False), plate(p, fonts, text, True)
    for key in ("close", "min"):
        images[key.upper()], images[key.upper() + "_H"] = window_button(key, False), window_button(key, True)
    images["BAR"], images["BAR_F"] = bar(p, False), bar(p, True)
    files = {}
    for name, im in images.items():
        files[name] = out / f"{name}.png"
        im.save(files[name], optimize=True)
    icon(fonts).save(out / "setup.ico", sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
    return files
