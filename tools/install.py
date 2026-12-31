"""把汉化文件放进游戏目录，或还原原版程序。"""
import argparse
import hashlib
import json
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXE, BACKUP, PACK = "strife-ve.exe", "strife-ve-original.exe", "strife-cn.wad"
NOTICE = "strife-cn-license.txt"  # 安装器放的许可说明


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def replace(src: Path, dst: Path) -> None:
    """先写临时文件再替换，中途失败不会留下半个文件。"""
    tmp = dst.with_name(dst.name + ".tmp")
    shutil.copyfile(src, tmp)
    try:
        tmp.replace(dst)
    except PermissionError:
        tmp.unlink()
        raise SystemExit(f"无法替换 {dst}，请先退出游戏")


def install(game: Path, exe: Path, pack: Path, original: str) -> None:
    live, kept = game / EXE, game / BACKUP
    for f in (exe, pack):
        if not f.exists():
            raise SystemExit(f"没有找到 {f}，请先构建")
    if digest(live) == original:
        shutil.copyfile(live, kept)
    if not kept.exists() or digest(kept) != original:
        raise SystemExit(f"{live} 不是支持的原版，也没有备份，没有改动任何文件")
    replace(pack, game / PACK)
    replace(exe, live)


def restore(game: Path, original: str) -> None:
    live, kept = game / EXE, game / BACKUP
    if kept.exists():
        if digest(kept) != original:
            raise SystemExit(f"{kept} 与原版不一致，没有改动任何文件")
        replace(kept, live)
        kept.unlink()
    (game / PACK).unlink(missing_ok=True)
    (game / NOTICE).unlink(missing_ok=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--game", required=True, type=Path, help="游戏目录")
    ap.add_argument("--restore", action="store_true", help="卸载汉化，还原原版程序")
    a = ap.parse_args()
    if not (a.game / EXE).exists():
        raise SystemExit(f"没有找到 {a.game / EXE}，请检查游戏目录")
    original = json.loads((ROOT / "docs/inputs.json").read_text(encoding="utf-8"))["game"][EXE]
    if a.restore:
        restore(a.game, original)
        print("已还原原版程序")
    else:
        install(a.game, ROOT / "build/engine" / EXE, ROOT / "build" / PACK, original)
        print(f"已安装。原版程序备份为 {BACKUP}")


if __name__ == "__main__":
    sys.exit(main())
