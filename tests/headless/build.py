"""编译无头测试程序：在引擎源码的副本里加入钩子和测试脚本，不影响发布的程序。

测试程序不含 Steam 接口，不会联网、计时或解锁成就。
"""
import argparse
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_engine  # noqa: E402

# (文件, 原文, 替换)，原文必须只出现一次
HOOKS = [
    ("i_main.c", "    if(gAppServices->CheckForRestart())\n", "    if(0)\n"),  # 空实现固定返回 1
    ("i_timer.c", "int  I_GetTime (void)\n{\n", "extern int hl_tic;\nint I_RealTime(void);\nint  I_GetTime (void)\n{\n    return hl_tic ? hl_tic : I_RealTime();\n}\nint I_RealTime(void)\n{\n"),
    ("i_timer.c", "int I_GetTimeMS(void)\n{\n", "static int I_RealTimeMS(void);\nint I_GetTimeMS(void)\n{\n    return hl_tic ? hl_tic * 1000 / 35 : I_RealTimeMS();\n}\nstatic int I_RealTimeMS(void)\n{\n"),
    ("strife/d_main.c", "    if (autostart)\n        main_loop_started = true;\n",
     "    if (autostart)\n        main_loop_started = true;\n    { extern void HL_Run(void); HL_Run(); }\n"),
    ("i_timer.c", "void I_Sleep(int ms)\n{\n", "void I_Sleep(int ms)\n{\n    if(hl_tic) { hl_tic++; return; }\n"),
    ("i_video.c", "    if (!(wflags & SDL_WINDOW_SHOWN) || (wflags & SDL_WINDOW_MINIMIZED))\n", "    if (0)\n"),
    ("i_video.c", "        RB_SwapBuffers();\n    }\n    else\n    {\n        FinishUpdateSoftware();",
     "        { extern void HL_Frame(void); HL_Frame(); }\n        RB_SwapBuffers();\n    }\n    else\n    {\n        FinishUpdateSoftware();"),
    ("i_video.c", "    windowscreen = SDL_CreateWindow(", "    flags = (flags & ~SDL_WINDOW_FULLSCREEN_DESKTOP) | SDL_WINDOW_HIDDEN;\n    windowscreen = SDL_CreateWindow("),
    ("cn_text.c", "    return (t = CN_Find(cn_strings, s)) ? t : s;\n",
     "    { extern void HL_Miss(const char *); if(!(t = CN_Find(cn_strings, s))) HL_Miss(s); }\n    return t ? t : s;\n"),
    ("cn_text.c", "    return code != '?' ? CN_Glyph(font, '?') : NULL;\n",
     "    { extern void HL_NoGlyph(unsigned int); HL_NoGlyph(code); }\n    return code != '?' ? CN_Glyph(font, '?') : NULL;\n"),
    ("cn_text.c", "        CN_DrawSpan(lx, y * CN_SCALE + ofs, s, len, def);\n",
     "        { extern void HL_Span(int, int, int, int, const char *, int);\n"
     "          HL_Span(lx, y * CN_SCALE + ofs, CN_SpanWidth(s, len, font), font->em, s, len); }\n"
     "        CN_DrawSpan(lx, y * CN_SCALE + ofs, s, len, def);\n"),
    # 缺字时一并记下正在处理的整句
    ("cn_text.c", "int CN_LineBreak(const char *s, cnstyle_t style, int maxwidth, int *next)\n{\n",
     "extern const char *hl_text;\nint CN_LineBreak(const char *s, cnstyle_t style, int maxwidth, int *next)\n{\n    hl_text = s;\n"),
    ("i_system.c", "    // Shutdown. Here might be other errors.\n",
     "    { FILE *f = fopen(\"error.txt\", \"a\"); if(f) { fputs(msgbuf, f); fclose(f); } }\n"),
    ("i_system.c", "exit_gui_popup = !M_ParmExists(\"-nogui\");", "exit_gui_popup = false;"),
]
PUBLIC = {"strife/p_dialog.c": ["int numleveldialogs;", "mapdialog_t *leveldialogs;",
                                "mapdialog_t *currentdialog;", "menu_t dialogmenu ="]}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", required=True, type=Path)
    ap.add_argument("--sdl2", required=True, type=Path)
    ap.add_argument("--source", type=Path, default=ROOT / "build/engine/source")
    a = ap.parse_args()
    out = ROOT / "build/headless"
    dst = out / "source"
    if dst.exists():
        shutil.rmtree(dst)
    shutil.copytree(a.source, dst)
    s = dst / "src"
    for name, old, new in HOOKS:
        t = (s / name).read_text(encoding="utf-8", errors="surrogateescape")
        if t.count(old) != 1:
            sys.exit(f"{name}: 找到 {t.count(old)} 处：{old!r}")
        (s / name).write_text(t.replace(old, new), encoding="utf-8", errors="surrogateescape", newline="\n")
    for name, decls in PUBLIC.items():
        t = (s / name).read_text(encoding="utf-8", errors="surrogateescape")
        for d in decls:
            t, n = re.subn(r"^static " + re.escape(d), d, t, flags=re.M)
            if n != 1:
                sys.exit(f"{name}: {d}")
        (s / name).write_text(t, encoding="utf-8", errors="surrogateescape", newline="\n")
    for f in ("hl_bot.c", "hl_gl.c"):
        shutil.copy(HERE / f, s)
    build_engine.build(a.game.resolve(), a.sdl2.resolve(), dst, out, steam=False)
    if "SteamService" in (out / "strife-ve.map").read_text(encoding="latin-1"):
        (out / "strife-ve.exe").unlink()
        sys.exit("测试程序仍然引用了 Steam 接口，已删除")


if __name__ == "__main__":
    main()
