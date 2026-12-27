"""用引擎的排版代码量所有译文，找出放不下的句子。

需要先运行 tools/build_wad.py 和 tests/build_render.py。
对话的位置算法与 p_dialog.c 的 P_DialogDrawer 相同。
"""
import argparse
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import gamefiles  # noqa: E402
import locale_data as ld  # noqa: E402

WHITE, SUBTITLE = 0, 4
BIN = ROOT / "build" / "test"


def measure(items):
    """items: [(样式, 最大宽度, 文本)]，返回 [(宽度, 行数)]。"""
    lines = "".join("W\t%d\t%d\t%s\n" % (s, w, t.replace("\n", "\\n")) for s, w, t in items)
    p = subprocess.run([str(BIN / "cn_render.exe")], cwd=BIN, input=lines.encode(),
                       capture_output=True, check=True)
    out = [tuple(map(int, x.split())) for x in p.stdout.decode().splitlines()]
    assert len(out) == len(items)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--game", type=Path, required=True)
    a = ap.parse_args()
    table = ld.load_strings()

    def zh(s):
        return table.get(ld.text_key(s), s) if s.strip() else s

    items, where = [], []
    bad = []
    for wad in ("strife1.wad", "SVE.wad"):
        for name, data in gamefiles.Wad(a.game / wad):
            if not name.startswith("SCRIPT"):
                continue
            for i, d in enumerate(gamefiles.parse_script(data)):
                ch = [c for c in d["choices"] if c["give"]]
                n = len(ch) + 1
                items.append((WHITE, 280, zh(d["text"])))
                where.append(("text", f"{wad}:{name}/{i}", n))
                for c, x in enumerate(ch):
                    t = f"{c + 1}) {zh(x['text'])}"
                    if x["amount"][0] > 0:
                        t = zh("%s for %d") % (t, x["amount"][0])
                    items.append((WHITE, 0, t))
                    where.append(("choice", f"{wad}:{name}/{i}/{c + 1}", n))
    for (kind, w, n), (width, lines), it in zip(where, measure(items), items):
        if kind == "text":
            bottom = 28 + 12 * lines
            line = 175 - 20 * n if bottom <= 175 - 20 * n else 199 - 20 * n
            if bottom > line + 4:
                bad.append(f"{w}: 正文 {lines} 行，压住选项（{n} 个）：{it[2]}")
        elif width > 258:
            bad.append(f"{w}: 选项宽 {width}：{it[2]}")

    for r in ld.read_tsv("ui.tsv"):  # 路人随机台词，只有“再见”一个选项
        if r["role"] == "dialogue":
            width, lines = measure([(WHITE, 280, ld.unescape(r["target"]))])[0]
            if 28 + 12 * lines > 159:
                bad.append(f"{r['source']}: {lines} 行")

    subs = [(r["voice"], p) for r in ld.read_tsv("subtitles.tsv") for p in r["target"].split("|")]
    for (v, p), (width, lines) in zip(subs, measure([(SUBTITLE, 280, p) for _, p in subs])):
        if lines > 2:
            bad.append(f"字幕 {v}: {lines} 行：{p}")

    print("\n".join(bad))
    print(f"对话文本 {len(items)} 条，字幕 {len(subs)} 屏，放不下 {len(bad)} 条")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
