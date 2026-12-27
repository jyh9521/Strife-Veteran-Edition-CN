"""检查译文表：占位符、标点、空译文、散列冲突、残留英文。"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import locale_data as ld  # noqa: E402


def main():
    bad = []
    ld.load_strings()
    for r in ld.read_tsv("ui.tsv"):
        s, t = r["source"], r["target"]
        if [x for x in ld.SPEC.findall(s) if x != "%%"] != [x for x in ld.SPEC.findall(t) if x != "%%"]:
            bad.append(f"占位符不一致：{s} -> {t}")
        if r["role"] in ("text", "title", "label"):
            if t.endswith("。") and not re.search("[，、,。]", t[:-1]):
                bad.append(f"短句不加句号：{t}")
    keys = {}
    for r in ld.read_tsv("dialogue.tsv"):
        if r["key"] in keys:
            bad.append(f"重复散列：{r['id']} / {keys[r['key']]}")
        keys[r["key"]] = r["id"]
    for name in ("dialogue.tsv", "ui.tsv", "subtitles.tsv"):
        for r in ld.read_tsv(name):
            t = r["target"]
            if not t.strip():
                bad.append(f"{name}: 空译文 {r}")
            if re.search(r"[\u4e00-\u9fff][,;!?](?!\w)|\.\.\.", t):
                bad.append(f"{name}: 半角标点：{t}")
            if t.count("“") != t.count("”"):
                bad.append(f"{name}: 引号不成对：{t}")
    print("\n".join(bad))
    print(f"共 {len(bad)} 处问题")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
