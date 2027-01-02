"""生成安装器：把编译好的程序、数据包、字体和界面图片打包成一个 exe。

先运行 build_engine.py 和 build_wad.py。结果在 dist/，玩家不需要安装任何运行库。
"""
import argparse
import ctypes
import hashlib
import io
import json
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

import build_engine

ROOT = Path(__file__).resolve().parent.parent
SRC, OUT = ROOT / "installer", ROOT / "build/installer"
sys.path.insert(0, str(SRC))
import art  # noqa: E402

FONT_NAME = "StrifeCN UI"
REPO = "https://github.com/jyh9521/Strife-Veteran-Edition-CN"
LZMS = 5


def compress(data: bytes) -> bytes:
    """用 Windows 自带的压缩接口，安装器里用同一套接口解压。"""
    cab = ctypes.WinDLL("cabinet", use_last_error=True)
    handle, size = ctypes.c_void_p(), ctypes.c_size_t()
    if not cab.CreateCompressor(LZMS, None, ctypes.byref(handle)):
        raise ctypes.WinError(ctypes.get_last_error())
    out = ctypes.create_string_buffer(len(data) + (1 << 20))
    ok = cab.Compress(handle, data, ctypes.c_size_t(len(data)), out, ctypes.c_size_t(len(out)), ctypes.byref(size))
    cab.CloseCompressor(handle)
    if not ok:
        raise ctypes.WinError(ctypes.get_last_error())
    return out.raw[:size.value]


def ui_font(path: Path) -> bytes:
    """界面字体：固定字重，只留 GB2312 的字。改过的字体要换名字。"""
    chars = {chr(c) for c in range(32, 127)}
    for hi in range(0xA1, 0xF8):
        for lo in range(0xA1, 0xFF):
            try:
                chars.add(bytes((hi, lo)).decode("gb2312"))
            except UnicodeDecodeError:
                pass
    font = instancer.instantiateVariableFont(TTFont(path), {"wght": 600})
    opt = subset.Options()
    opt.layout_features, opt.hinting, opt.notdef_outline = [], False, True
    opt.name_IDs = [0, 1, 2, 3, 4, 5, 6, 13, 14]
    s = subset.Subsetter(opt)
    s.populate(text="".join(chars))
    s.subset(font)
    for rec in list(font["name"].names):
        if rec.nameID in (1, 3, 4, 6):
            font["name"].setName(FONT_NAME.replace(" ", "") if rec.nameID == 6 else FONT_NAME,
                                 rec.nameID, rec.platformID, rec.platEncID, rec.langID)
        elif rec.nameID == 2:
            font["name"].setName("Regular", 2, rec.platformID, rec.platEncID, rec.langID)
    font["OS/2"].usWeightClass = 400
    font["OS/2"].fsSelection = 0x40
    font["head"].macStyle = 0
    buf = io.BytesIO()
    font.save(buf)
    return buf.getvalue()


def notice(cfg: dict) -> bytes:
    """随补丁放进游戏目录的许可说明。"""
    text = f"""{cfg['title']} {cfg['version']}

strife-ve.exe 是在 Strife: Veteran Edition 源码上修改并重新编译的程序，使用 GNU GPL 第 2 版，不提供任何担保。
strife-cn.wad 是译文和字库，译文使用 CC BY-SA 4.0，字形来自思源黑体和思源宋体，使用 SIL Open Font License 1.1。
修改内容和编译方法：{REPO}
原版源码：游戏目录里的 strife-ve-src.tar.bz2。
游戏及其素材的权利归原权利人所有。

======================================================================
GNU GENERAL PUBLIC LICENSE
======================================================================

{(ROOT / 'engine/COPYING.txt').read_text(encoding='utf-8')}

======================================================================
SIL OPEN FONT LICENSE
======================================================================

{(SRC / 'OFL.txt').read_text(encoding='utf-8')}"""
    return b"\xef\xbb\xbf" + text.replace("\r\n", "\n").replace("\n", "\r\n").encode("utf-8")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--fonts", type=Path, default=ROOT / "build/fonts")
    ap.add_argument("--keep-art", action="store_true", help="沿用上次画好的图片")
    a = ap.parse_args()

    cfg = json.loads((SRC / "config.json").read_text(encoding="utf-8"))
    original = json.loads((ROOT / "docs/inputs.json").read_text(encoding="utf-8"))["game"]["strife-ve.exe"]
    exe, pack = (ROOT / "build/engine/strife-ve.exe").read_bytes(), (ROOT / "build/strife-cn.wad").read_bytes()
    OUT.mkdir(parents=True, exist_ok=True)

    if a.keep_art and (OUT / "art/BG.png").exists():
        images = {f.stem: f for f in (OUT / "art").glob("*.png")}
    else:
        images = art.build(a.fonts, OUT / "art", cfg["title"], cfg["version"])

    parts = {"IDR_EXE": exe, "IDR_PACK": pack, "IDR_NOTICE": notice(cfg), "IDR_FONT": ui_font(a.fonts / "NotoSansSC-VF.ttf")}
    rc = ['#include <windows.h>', '#include "resource.h"', 'IDI_SETUP ICON "art/setup.ico"',
          f'1 RT_MANIFEST "{(SRC / "setup.manifest").as_posix()}"']
    for name, data in parts.items():
        packed = compress(data)
        (OUT / f"{name}.bin").write_bytes(packed)
        rc.append(f'{name} RCDATA "{name}.bin"')
        print(name, len(data), "->", len(packed))
    rc += [f'{name} PNG "art/{name}.png"' for name in sorted(images)]
    nums = ",".join((cfg["version"] + ".0").split("."))
    rc.append(f"""1 VERSIONINFO
FILEVERSION {nums}
PRODUCTVERSION {nums}
FILEOS VOS_NT_WINDOWS32
FILETYPE VFT_APP
BEGIN
  BLOCK "StringFileInfo" BEGIN BLOCK "080404b0" BEGIN
    VALUE "FileDescription", L"{cfg['title']}"
    VALUE "ProductName", L"{cfg['title']}"
    VALUE "FileVersion", "{cfg['version']}"
    VALUE "ProductVersion", "{cfg['version']}"
  END END
  BLOCK "VarFileInfo" BEGIN VALUE "Translation", 0x0804, 1200 END
END""")
    (OUT / "setup.rc").write_text("#pragma code_page(65001)\n" + "\n".join(rc) + "\n", encoding="utf-8")

    def text(name, value):
        return f"#define {name} {json.dumps(value, ensure_ascii=False)}\n"
    (OUT / "payload.h").write_text(
        "#pragma once\n" + text("ORIGINAL_SHA256", original) + text("EXE_SHA256", hashlib.sha256(exe).hexdigest())
        + text("PACK_SHA256", hashlib.sha256(pack).hexdigest())
        + "".join(f"#define {k} L{json.dumps(v, ensure_ascii=False)}\n" for k, v in (
            ("VERSION_TEXT", cfg["version"]), ("TITLE_TEXT", cfg["title"]), ("FONT_NAME", FONT_NAME),
            ("BLOG_URL", cfg["blog"]), ("BILI_URL", cfg["bilibili"]))), encoding="utf-8")

    env = build_engine.vc_env()
    build_engine.run(["rc", "/nologo", f"/I{SRC}", "/fosetup.res", "setup.rc"], env, OUT)
    out = ROOT / "dist" / f"Strife-Veteran-Edition-CN-v{cfg['version']}.exe"
    out.parent.mkdir(exist_ok=True)
    build_engine.run(["cl", "/nologo", "/O2", "/MT", "/EHsc", "/W3", "/utf-8", "/std:c++17", "/DUNICODE", "/D_UNICODE",
                      "/DWINVER=0x0A00", "/D_WIN32_WINNT=0x0A00", "/Brepro", f"/I{SRC}", "/I.", SRC / "main.cpp", SRC / "core.cpp",
                      "setup.res", "/Fe:setup.exe", "/link", "/subsystem:windows", "/manifest:no", "/Brepro", "/opt:ref",
                      "user32.lib", "gdi32.lib", "gdiplus.lib", "shell32.lib", "shlwapi.lib", "ole32.lib", "advapi32.lib",
                      "bcrypt.lib", "cabinet.lib"], env, OUT)
    data = (OUT / "setup.exe").read_bytes()
    out.write_bytes(data)
    print(out, len(data), hashlib.sha256(data).hexdigest())
    if not (cfg["blog"] and cfg["bilibili"]):
        print("注意：installer/config.json 还没有填博客或哔哩哔哩网址")


if __name__ == "__main__":
    main()
