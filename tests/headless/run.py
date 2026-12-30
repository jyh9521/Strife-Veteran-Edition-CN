"""并行运行无头测试，汇总日志。只使用游戏文件的副本，不启动 Steam，不碰存档。"""
import argparse
import os
import shutil
import subprocess
import sys
import time
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
OUT = ROOT / "build/headless"
FILES = ["strife1.wad", "SVE.wad", "voices.wad"]
CFG = """fullscreen 0
screen_width {w}
screen_height {h}
gl_enable_renderer {gl}
gl_enable_vsync 0
skip_movies 1
fullscreen_hud {hud}
"""


def prepare(game: Path):
    base = OUT / "game"
    base.mkdir(parents=True, exist_ok=True)
    dlls = [f for f in game.glob("*.dll") if "steam" not in f.name.lower()]
    for f in [game / n for n in FILES] + dlls + [game / "gamecontrollerdb.txt"]:
        if not (base / f.name).exists():
            shutil.copyfile(f, base / f.name)
    return base


def run(job):
    name, args, gl, base, limit = job
    d = OUT / "runs" / name
    if d.exists():
        shutil.rmtree(d)
    (d / "shots").mkdir(parents=True)
    for f in base.iterdir():
        os.link(f, d / f.name)
    shutil.copyfile(OUT / "strife-ve.exe", d / "strife-ve.exe")
    shutil.copyfile(ROOT / "build/strife-cn.wad", d / "strife-cn.wad")
    (d / "chocolate-strife.cfg").write_text(CFG.format(w=800, h=600, gl=int(gl), hud=int(gl)))
    env = dict(os.environ, SDL_AUDIODRIVER="dummy")  # 窗口是隐藏的
    # 系统 MIDI 不经过 SDL 的声音驱动，dummy 静不了音，必须加 -nosound
    t = time.time()
    with open(d / "out.txt", "wb") as o:
        try:
            rc = subprocess.run([d / "strife-ve.exe", "-nograph", "-warp", "2", "-nogui", "-nosound", "-hl", *args],
                                cwd=d, env=env, stdout=o, stderr=o, timeout=limit,
                                creationflags=subprocess.CREATE_NO_WINDOW).returncode
        except subprocess.TimeoutExpired:
            rc = "超时"
    log = (d / "hl.log").read_text(encoding="utf-8", errors="replace") if (d / "hl.log").exists() else ""
    return name, rc, time.time() - t, log


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--game", required=True, type=Path)
    ap.add_argument("--only", nargs="*", help="只跑名称以此开头的项目")
    ap.add_argument("--jobs", type=int, default=max(2, (os.cpu_count() or 4) // 2))
    ap.add_argument("--repeat", type=int, default=1, help="每项重复几次，用来找偶发问题")
    ap.add_argument("--timeout", type=int, default=500)
    a = ap.parse_args()
    base = prepare(a.game)
    jobs = [("menu", ["menu"], False), ("menu-gl", ["menu"], True), ("idle", ["idle"], True), ("signs", ["signs"], True)]
    jobs += [(f"play-{e}", ["play", e], False) for e in ("good", "blah", "bad")]
    jobs += [(f"end-{e}", ["end", e], False) for e in ("good", "blah", "bad")]
    jobs += [("play-good-gl", ["play", "good"], True)]
    jobs += [(f"talk-{m:02d}", ["talk", *map(str, range(m, min(m + 3, 36)))], False) for m in range(1, 36, 3)]
    jobs = [j for j in jobs if not a.only or any(j[0].startswith(o) for o in a.only)]
    jobs += [(f"{n}-r{i}", *j) for i in range(2, a.repeat + 1) for n, *j in jobs]
    kinds, failed = defaultdict(dict), False
    with ThreadPoolExecutor(a.jobs) as ex:
        for name, rc, sec, log in ex.map(run, [(*j, base, a.timeout) for j in jobs]):
            ok = rc == 0 and "\nDONE\t" in log and "\nFAIL\t" not in log
            failed |= not ok
            print(f"{'通过' if ok else '失败'} {name}: 返回值 {rc}，{sec:.0f} 秒")
            for line in log.splitlines():
                p = line.split("\t", 2)
                if len(p) > 1:
                    kinds[p[0]].setdefault(p[-1], f"{name}/{p[1]}")
    with open(OUT / "report.txt", "w", encoding="utf-8") as f:
        for k in sorted(kinds):
            f.write(f"== {k} {len(kinds[k])}\n")
            for t, w in kinds[k].items():
                f.write(f"{w}\t{t}\n")
    print({k: len(v) for k, v in kinds.items()})
    return failed


if __name__ == "__main__":
    sys.exit(main())
