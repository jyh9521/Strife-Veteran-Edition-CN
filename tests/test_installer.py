"""安装器的命令行测试：在临时目录里用假文件和真的原版程序各跑一遍。

原版程序用环境变量 STRIFE_ORIGINAL 指定，没有就跳过。
"""
import ctypes
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = json.loads((ROOT / "installer/config.json").read_text(encoding="utf-8"))["version"]
SETUP = ROOT / "build/installer/setup.exe"
ORIGINAL = os.environ.get("STRIFE_ORIGINAL")
OK, NOTFOUND, UNSUPPORTED, RUNNING, DENIED, DISKFULL, IO, NOBACKUP = range(8)
EXE, BACKUP, PACK, NOTICE = "strife-ve.exe", "strife-ve-original.exe", "strife-cn.wad", "strife-cn-license.txt"


@unittest.skipUnless(SETUP.exists() and ORIGINAL, "没有安装器或原版程序")
class InstallerTest(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.dir = Path(t.name) / "游戏 目录"
        self.dir.mkdir()
        self.original = Path(ORIGINAL).read_bytes()
        self.new = (ROOT / "build/engine" / EXE).read_bytes()
        (self.dir / EXE).write_bytes(self.original)
        (self.dir / "save.ssg").write_bytes(b"save")

    def run_setup(self, what, path=None):
        return subprocess.run([str(SETUP), what, str(path or self.dir)]).returncode

    def names(self):
        return sorted(p.name for p in self.dir.iterdir())

    def test_install_update_restore(self):
        for _ in range(2):
            self.assertEqual(self.run_setup("/install"), OK)
            self.assertEqual((self.dir / EXE).read_bytes(), self.new)
            self.assertEqual((self.dir / BACKUP).read_bytes(), self.original)
            self.assertEqual((self.dir / PACK).read_bytes(), (ROOT / "build" / PACK).read_bytes())
            self.assertEqual(self.names(), sorted([EXE, BACKUP, PACK, NOTICE, "save.ssg"]))
        (self.dir / EXE).write_bytes(b"older patch")
        (self.dir / PACK).write_bytes(b"older pack")
        self.assertEqual(self.run_setup("/install"), OK)
        self.assertEqual((self.dir / EXE).read_bytes(), self.new)
        self.assertEqual(self.run_setup("/restore"), OK)
        self.assertEqual((self.dir / EXE).read_bytes(), self.original)
        self.assertEqual(self.names(), ["save.ssg", EXE])

    def test_steam_verify_then_install(self):
        self.assertEqual(self.run_setup("/install"), OK)
        (self.dir / EXE).write_bytes(self.original)
        self.assertEqual(self.run_setup("/install"), OK)
        self.assertEqual((self.dir / BACKUP).read_bytes(), self.original)

    def test_trailing_dot(self):
        # 提升权限时传的目录末尾带一个点
        self.assertEqual(self.run_setup("/install", f"{self.dir}\\."), OK)
        self.assertEqual((self.dir / EXE).read_bytes(), self.new)

    def test_refuses(self):
        self.assertEqual(self.run_setup("/install", self.dir / "none"), NOTFOUND)
        (self.dir / EXE).write_bytes(b"other game")
        self.assertEqual(self.run_setup("/install"), UNSUPPORTED)
        self.assertEqual(self.run_setup("/restore"), NOBACKUP)
        self.assertEqual((self.dir / EXE).read_bytes(), b"other game")
        self.assertEqual(self.names(), ["save.ssg", EXE])

    def test_damaged_backup(self):
        self.assertEqual(self.run_setup("/install"), OK)
        (self.dir / BACKUP).write_bytes(b"broken")
        self.assertEqual(self.run_setup("/restore"), NOBACKUP)
        self.assertEqual((self.dir / EXE).read_bytes(), self.new)
        # 游戏程序是认识的，重新安装仍然可以
        self.assertEqual(self.run_setup("/install"), OK)

    def test_running(self):
        # 换成一个会停住的程序，模拟游戏正在运行
        self.assertEqual(self.run_setup("/install"), OK)
        shutil.copy(Path(os.environ["SystemRoot"]) / "System32/ping.exe", self.dir / EXE)
        p = subprocess.Popen([str(self.dir / EXE), "-n", "30", "127.0.0.1"], stdout=subprocess.DEVNULL)
        try:
            self.assertEqual(self.run_setup("/install"), RUNNING)
            self.assertEqual(self.run_setup("/restore"), RUNNING)
        finally:
            p.kill()
            p.wait()
        self.assertNotIn(EXE + ".tmp", self.names())

    def test_no_permission(self):
        user = f"{os.environ['USERDOMAIN']}\\{os.environ['USERNAME']}"
        subprocess.run(["icacls", str(self.dir), "/deny", f"{user}:(WD)"], check=True, capture_output=True)
        try:
            self.assertEqual(self.run_setup("/install"), DENIED)
        finally:
            subprocess.run(["icacls", str(self.dir), "/remove:d", user], check=True, capture_output=True)
        self.assertEqual(self.names(), ["save.ssg", EXE])


if __name__ == "__main__":
    ctypes.windll.kernel32.SetErrorMode(3)
    unittest.main()
