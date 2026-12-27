"""读取游戏 WAD 里的对话、任务日志和配音。只读，不修改游戏文件。"""
import hashlib
import struct
from pathlib import Path

INPUTS = {
    # 文件名: SHA-256
    "strife1.wad": "81e4d4402853392fbf2ebf52f9c19cf97754a84f6dd3e5919036241de1ffe52a",
    "SVE.wad": "6b4b969737d1b41a63883deabef8e5eaf8c1394052ca5ec635608c39b636dfb3",
    "voices.wad": "3f7a9c37a23dc30bb3b8415e782ea6c78d59e6b2ed4b50ae255ff0365349110c",
}

# 正式版对话记录：6 个 int，姓名 16，配音 8，背景 8，正文 320，5 个选项
RECORD = 0x5EC
CHOICE = 228


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def text(b: bytes) -> str:
    return b.split(b"\0")[0].decode("latin-1")


class Wad:
    def __init__(self, path: Path):
        self.path = path
        self.data = path.read_bytes()
        magic, n, ofs = struct.unpack("<4sii", self.data[:12])
        if magic not in (b"IWAD", b"PWAD"):
            raise ValueError(f"{path} 不是 WAD 文件")
        self.lumps = []
        for i in range(n):
            pos, size, name = struct.unpack("<ii8s", self.data[ofs + i * 16:ofs + i * 16 + 16])
            self.lumps.append((text(name).upper(), pos, size))

    def __iter__(self):
        for name, pos, size in self.lumps:
            yield name, self.data[pos:pos + size]

    def get(self, name: str):
        # 引擎从后往前找，同名时后面的生效
        for n, pos, size in reversed(self.lumps):
            if n == name:
                return self.data[pos:pos + size]
        return None


def parse_script(data: bytes):
    """返回对话记录列表。"""
    if len(data) % RECORD:
        raise ValueError(f"对话块大小 {len(data)} 不是 {RECORD} 的整数倍")
    out = []
    for r in range(0, len(data), RECORD):
        rec = data[r:r + RECORD]
        ints = struct.unpack("<6i", rec[:24])
        d = {
            "speaker": ints[0], "jump": ints[5],
            "name": text(rec[24:40]), "voice": text(rec[40:48]), "back": text(rec[48:56]),
            "text": text(rec[56:376]), "choices": [],
        }
        for c in range(5):
            b = rec[376 + c * CHOICE:376 + (c + 1) * CHOICE]
            v = struct.unpack("<7i", b[:28])
            nxt, obj = struct.unpack("<2i", b[140:148])
            d["choices"].append({
                "give": v[0], "need": v[1:4], "amount": v[4:7],
                "text": text(b[28:60]), "ok": text(b[60:140]), "next": nxt, "log": obj,
                "no": text(b[148:228]),
            })
        out.append(d)
    return out
