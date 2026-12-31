"""编译带中文支持的 strife-ve.exe。

源码取自游戏目录自带的 strife-ve-src.tar.bz2（GPL v2），先套用 engine/ 里的改动再编译。
导入库从游戏自带的 DLL 生成，所以编译结果直接使用原版的 SDL2、SteamService 和 FFmpeg DLL。
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC_SHA256 = "3d95482fe0bea784fa41568fc4f51fc2706b35c23fa61398cf1b9b1eb8eda779"

ENGINE_EXCLUDE = {
    # 其他平台或未使用的文件
    "d_dedicated.c", "i_cdmus.c", "i_switchservices.c", "i_theoraplay.c",
    "i_videohr.c", "i_ymfminter.c", "z_native.c", "w_file_posix.c",
}


def find_vcvars() -> Path:
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    out = subprocess.run(
        [str(vswhere), "-latest", "-products", "*", "-requires",
         "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"],
        capture_output=True, text=True, check=True).stdout.strip()
    if not out:
        sys.exit("没有找到 Visual Studio C++ 生成工具")
    return Path(out.splitlines()[0]) / "VC/Auxiliary/Build/vcvarsall.bat"


def vc_env() -> dict:
    # cmd 对带引号的整条命令有特殊处理，写成临时批处理最稳妥
    bat = ROOT / "build" / "vcenv.bat"
    bat.parent.mkdir(exist_ok=True)
    bat.write_text(f'@call "{find_vcvars()}" x86 >nul\r\n@set\r\n', encoding="mbcs")
    out = subprocess.run(["cmd", "/c", str(bat)], capture_output=True, text=True,
                         encoding="mbcs", errors="replace", check=True).stdout
    env = dict(line.split("=", 1) for line in out.splitlines() if "=" in line)
    if "INCLUDE" not in env:
        sys.exit("vcvarsall.bat 没有设置编译环境")
    return env


def run(cmd, env, cwd):
    exe = shutil.which(cmd[0], path=env.get("Path") or env.get("PATH"))
    p = subprocess.run([exe or cmd[0], *map(str, cmd[1:])], env=env, cwd=cwd,
                       capture_output=True, text=True, encoding="mbcs", errors="replace")
    if p.returncode:
        print(p.stdout, p.stderr)
        sys.exit(f"失败：{cmd[0]}")
    return p.stdout


def prepare_source(game: Path, dest: Path):
    """解出原版源码，套用补丁并放入新增文件。"""
    tar = game / "strife-ve-src.tar.bz2"
    got = hashlib.sha256(tar.read_bytes()).hexdigest()
    if got != SRC_SHA256:
        sys.exit(f"{tar.name} 与支持的版本不一致：{got}")
    if dest.exists():
        shutil.rmtree(dest)
    dest.mkdir(parents=True)
    keep = ("src", "textscreen", "pcsound", "opl", "msvc2015", "lpng1612", "zlib", "ffmpeg", "data", "xcode", "sdl2_mixer")
    with tarfile.open(tar) as t:
        for m in t:
            parts = m.name.split("/")
            if m.isfile() and parts[0] == "strife-ve-src" and len(parts) > 2 and parts[1] in keep:
                if parts[1] == "sdl2_mixer" and parts[-1] != "SDL_mixer.h":
                    continue
                if parts[1] == "xcode" and "Headers" not in parts:
                    continue
                out = dest.joinpath(*parts[1:])
                if not out.resolve().is_relative_to(dest.resolve()):
                    sys.exit(f"压缩包路径异常：{m.name}")
                out.parent.mkdir(parents=True, exist_ok=True)
                out.write_bytes(t.extractfile(m).read())
    subprocess.run(["git", "apply", "--no-index", "-p1", "--whitespace=nowarn", "--directory", dest.relative_to(ROOT).as_posix(),
                    str(ROOT / "engine/strife-cn.patch")], cwd=ROOT, check=True)
    for f in (ROOT / "engine/src").iterdir():
        shutil.copy(f, dest / "src")


def import_lib(dll: Path, out: Path, env):
    import pefile
    pe = pefile.PE(str(dll), fast_load=True)
    pe.parse_data_directories([pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"]])
    if pe.FILE_HEADER.Machine != 0x14C:
        sys.exit(f"{dll.name} 不是 32 位 DLL")
    names = [e.name.decode() for e in pe.DIRECTORY_ENTRY_EXPORT.symbols if e.name]
    d = out.with_suffix(".def")
    d.write_text(f"LIBRARY {dll.name}\nEXPORTS\n" + "\n".join(names) + "\n")
    run(["lib", "/nologo", f"/def:{d}", f"/out:{out}", "/machine:x86"], env, out.parent)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", required=True, type=Path, help="游戏目录")
    ap.add_argument("--sdl2", required=True, type=Path, help="SDL2-devel-VC 解压目录（含 include 和 lib/x86）")
    ap.add_argument("--source", type=Path, help="直接使用已经改好的源码目录（开发用）")
    a = ap.parse_args()
    a.game, a.sdl2 = a.game.resolve(), a.sdl2.resolve()

    work = ROOT / "build/engine"
    src = a.source.resolve() if a.source else work / "source"
    if not a.source:
        prepare_source(a.game, src)
    build(a.game, a.sdl2, src, work, incremental=bool(a.source))


def build(game: Path, sdl2: Path, src: Path, work: Path, incremental=False, steam=True):
    """编译 src，结果放在 work/strife-ve.exe。"""
    env = vc_env()
    obj, lib = work / "obj", work / "lib"
    if obj.exists() and not incremental:
        shutil.rmtree(obj)
    obj.mkdir(parents=True, exist_ok=True)
    lib.mkdir(exist_ok=True)

    dlls = ["SDL2", "SDL2_mixer", "SDL2_net", "SteamService",
            "avcodec-56", "avformat-56", "avutil-54", "swresample-1", "swscale-3"]
    for d in dlls:
        import_lib(game / f"{d}.dll", lib / f"{d}.lib", env)

    # 只从自带的旧框架里取 SDL_mixer / SDL_net 头文件，SDL 本体用 SDL2 的
    inc = work / "include"
    if inc.exists():
        shutil.rmtree(inc)
    inc.mkdir()
    fw = src / "xcode/Chocolate/Frameworks"
    shutil.copy(src / "sdl2_mixer/SDL_mixer.h", inc)
    shutil.copy(fw / "SDL_net.framework/Versions/A/Headers/SDL_net.h", inc)
    header = (fw / "SteamService.framework/Versions/A/Headers/steamService.h").read_text(encoding="latin-1")
    (inc / "steamService.h").write_text(header.replace("dllexport", "dllimport"), encoding="latin-1")

    files = []
    s = src / "src"
    files += [f for f in s.glob("*.c") if f.name not in ENGINE_EXCLUDE]
    files += list((s / "opengl").glob("*.c")) + list((s / "strife").glob("*.c"))
    files += [f for f in (src / "opl").glob("*.c") if f.name not in ("opl_linux.c", "opl_obsd.c", "ioperm_sys.c")]
    files += [src / "pcsound" / n for n in ("pcsound.c", "pcsound_sdl.c", "pcsound_win32.c")]
    files += [f for f in (src / "textscreen").glob("txt_*.c")]
    files += [src / "opl/ioperm_sys.c", src / "msvc2015/win_opendir.c"]
    files += [f for f in (src / "lpng1612").glob("png*.c") if f.name != "pngtest.c"]
    files += list((src / "zlib").glob("*.c"))

    incs = [src / "msvc2015", s, s / "opengl", s / "strife", src / "textscreen", src / "pcsound",
            src / "opl", inc, sdl2 / "include", src / "lpng1612", src / "zlib", src / "ffmpeg/include"]
    defs = ["WIN32", "_USE_STEAM_", "_CRT_SECURE_NO_WARNINGS", "_CRT_SECURE_NO_DEPRECATE",
            "_CRT_NONSTDC_NO_DEPRECATE", 'PROGRAM_PREFIX="chocolate-"', "_WINSOCK_DEPRECATED_NO_WARNINGS"]
    if not steam:
        defs.remove("_USE_STEAM_")
    # 不用 /fp:fast 以外的激进选项，保持与原工程 Release 配置一致
    flags = ["/nologo", "/c", "/O2", "/MD", "/Gy", "/arch:SSE2", "/fp:fast", "/W1", "/TC", "/utf-8",
             "/wd4996", "/Brepro"]
    flags += [f"/I{i}" for i in incs] + [f"/D{d}" for d in defs]
    rsp = work / "cl.rsp"

    def compile_one(f: Path):
        o = obj / ("_".join(f.relative_to(src).parts)[:-2] + ".obj")
        if incremental and o.exists() and o.stat().st_mtime > max(f.stat().st_mtime, newest_header):
            return o, ""
        return o, run(["cl", *flags, f"/Fo{o}", f.relative_to(src)], env, src)  # 相对路径，程序里不会带上本机目录

    newest_header = max(h.stat().st_mtime for h in s.rglob("*.h"))
    with ThreadPoolExecutor(max(2, (os.cpu_count() or 4) // 2)) as ex:
        res = list(ex.map(compile_one, files))
    log = "\n".join(t for _, t in res if "warning" in t or "error" in t)
    (work / "warnings.txt").write_text(log, encoding="utf-8")

    run(["rc", "/nologo", f"/fo{obj / 'win32.res'}", src / "msvc2015/win32.rc"], env, src / "msvc2015")
    exe = work / "strife-ve.exe"
    rsp.write_text("\n".join(f'"{o}"' for o, _ in res) + f'\n"{obj / "win32.res"}"\n', encoding="utf-8-sig")
    libs = [lib / f"{d}.lib" for d in dlls] + [sdl2 / "lib/x86/SDL2main.lib"]
    run(["link", "/nologo", f"/out:{exe}", "/subsystem:windows", "/machine:x86", "/opt:ref", "/opt:icf",
         "/Brepro", f"/map:{work / 'strife-ve.map'}", "/manifest:embed", f"@{rsp}", *libs,
         "opengl32.lib", "user32.lib", "gdi32.lib", "advapi32.lib", "shell32.lib", "ole32.lib",
         "winmm.lib", "ws2_32.lib"], env, work)
    print(exe, exe.stat().st_size, hashlib.sha256(exe.read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
