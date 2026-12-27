"""编译离线排版测试程序 build/test/cn_render.exe。"""
import argparse
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_engine  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--source", type=Path, default=ROOT / "build/engine/source",
                    help="已套用补丁的引擎源码")
    ap.add_argument("--sdl2", type=Path, required=True, help="SDL2 头文件目录")
    a = ap.parse_args()
    out = ROOT / "build" / "test"
    out.mkdir(parents=True, exist_ok=True)
    s = a.source.resolve() / "src"
    build_engine.run(
        ["cl", "/nologo", "/O2", "/utf-8", "/W2", "/DCN_TEST", "/D_CRT_SECURE_NO_WARNINGS",
         f"/I{s}", f"/I{s / 'strife'}", f"/I{a.sdl2.resolve()}", f"/Fe{out / 'cn_render.exe'}",
         ROOT / "tests/cn_render.c", s / "cn_text.c", s / "cn_popup.c", s / "tables.c"],
        build_engine.vc_env(), out)
    shutil.copy(ROOT / "build/strife-cn.wad", out)
    print(out / "cn_render.exe")


if __name__ == "__main__":
    main()
