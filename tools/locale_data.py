"""译文表的读写与散列。

locales/zh-CN/
  dialogue.tsv   id, key, target           对话和任务日志，原文在游戏 WAD 里，只存散列
  ui.tsv         role, source, target      引擎源码里的文字（GPL），附原文
  subtitles.tsv  voice, target             配音字幕，| 表示换屏
"""
import csv
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LOCALE = ROOT / "locales" / "zh-CN"
SPEC = re.compile(r"%(?:%|[-+ #0]*\d*(?:\.\d+)?[a-zA-Z])")


def normalize(s: str) -> bytes:
    """与 cn_text.c 的 CN_Hash 一致：空白和下划线合并成一个空格，字母转大写。"""
    s = re.sub(r"[ _\n\r\t]+", " ", s).strip(" ")
    return re.sub(r"[a-z]", lambda m: m.group().upper(), s).encode("latin-1")


def text_key(s: str) -> int:
    h = 14695981039346656037
    for b in normalize(s):
        h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h


def unescape(s: str) -> str:
    return s.replace("\\n", "\n")


def read_tsv(name: str) -> list:
    with open(LOCALE / name, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def write_tsv(name: str, fields: list, rows: list) -> None:
    with open(LOCALE / name, "w", encoding="utf-8", newline="\n") as f:
        f.write("\t".join(fields) + "\n")
        for r in rows:
            f.write("\t".join(str(r[k]) for k in fields) + "\n")


def load_strings() -> dict:
    """返回 {散列: 译文}。同一散列出现两种译文时报错。"""
    table = {}

    def add(key, target, where):
        if table.setdefault(key, target) != target:
            raise ValueError(f"{where}: 同一原文有两种译文：{table[key]!r} / {target!r}")

    for r in read_tsv("dialogue.tsv"):
        add(int(r["key"], 16), unescape(r["target"]), r["id"])
    for r in read_tsv("ui.tsv"):
        source, target = unescape(r["source"]), unescape(r["target"])
        add(text_key(source), target, source)
        # 进入关卡的提示只取“AREA nn: ”之后的地名
        m = re.match(r"(?:AREA|DEMO) .\d: ?(.*)", source)
        if m:
            table.setdefault(text_key(m.group(1)), target.split("：", 1)[1])
    return table


def load_subtitles() -> dict:
    return {text_key(r["voice"]): r["target"] for r in read_tsv("subtitles.tsv")}
