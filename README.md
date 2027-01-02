# 《冲突：老兵版》简体中文汉化

这是 PC 版《冲突：老兵版》（*Strife: Veteran Edition*）的简体中文汉化工程。游戏自带引擎的 GPL 源码，汉化在源码上加入中文显示和字幕，重新编译 `strife-ve.exe`，译文和字库放在单独的 `strife-cn.wad` 里。仓库里只有工具、引擎改动、译文和文档，补丁要用自己的正版游戏在本地生成。

**当前版本：1.0.0。** 编译、译文表和对话排版已经离线校验，并用脚本自动跑过主线关卡（2 到 29 关）和三种结局。之后已手动完整通关，译文已逐条审阅。手柄和多人模式没有测试。

## 安装

到 [Releases](https://github.com/jyh9521/Strife-Veteran-Edition-CN/releases) 下载安装器，退出游戏后运行，点「安装汉化」。

也可以按下文“从源码构建”自己生成补丁，退出游戏后执行：

```powershell
python tools/install.py --game "<游戏目录>"
```

脚本把原版程序备份为 `strife-ve-original.exe`，再放入新程序和 `strife-cn.wad`，不改动其他文件。启动参数加 `-english` 可以临时切回英文。卸载并还原原版程序：

```powershell
python tools/install.py --game "<游戏目录>" --restore
```

## 覆盖范围

| 内容 | 状态 |
|---|---|
| 对话、选项和任务日志 | 已翻译，1029 条 |
| 菜单、设置说明、物品、地名、提示和路人台词 | 已翻译，932 条 |
| 过场旁白、结局和黑鸟的无线电语音 | 英文配音，加中文字幕，184 段 |
| 菜单标题、帮助页、状态弹窗里的图片文字 | 运行时改用中文字体绘制 |
| 场景里的招牌、横幅、门锁屏幕和弹药箱 | 34 张贴图，在内存中改写成中文，只在“高画质”渲染下生效 |
| 标题画面和主菜单的 LOGO | 按原 LOGO 的风格重画成中文，在内存中替换 |
| 制作公司标志、版权信息、制作人员名单、GPL 许可文本、键名 | 保留英文 |

无线电语音没有官方文本，字幕按听写的英文翻译，个别词句可能有出入。

适用于 Steam 版（buildid 7919178）。GOG 版没有测试。

## 安装器

`Strife-Veteran-Edition-CN-v1.0.0.exe` 是给玩家用的安装程序，在 Windows 10 和 11 上双击运行，不需要另装运行库。它会：

- 从 Steam 的游戏库里自动找到游戏，找不到时可以手动选择文件夹。
- 核对游戏版本，备份原版程序，再安装汉化。已经装过旧版的会更新。
- 随时还原成原版。存档和设置不受影响。

安装器里只有重新编译的程序、译文和字库，不含原版游戏的素材。它没有数字签名，Windows 可能提示“未知发布者”。

## 从源码构建

需要：

- Python 3.12 或更新版本
- Visual Studio 的 C++ 生成工具（x86）
- [SDL2 开发包](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10)（`SDL2-devel-2.32.10-VC.zip`）
- 放在 `build/fonts/` 的 `NotoSansSC-VF.ttf`（[思源黑体](https://github.com/google/fonts/tree/main/ofl/notosanssc)）和 `NotoSerifSC-VF.ttf`（[思源宋体](https://github.com/google/fonts/tree/main/ofl/notoserifsc)）

在仓库根目录执行，尖括号里的内容换成实际路径：

```powershell
python -m pip install -r requirements.txt
python tools/build_engine.py --game "<游戏目录>" --sdl2 "<SDL2 目录>"
python tools/build_wad.py
python tools/build_installer.py
```

构建脚本只读取游戏目录，结果写在 `build/`，安装器在 `dist/`。开发时也可以用 `python tools/install.py --game "<游戏目录>"` 直接安装。运行测试：

```powershell
python -m unittest discover -s tests
python tests/build_render.py --sdl2 "<SDL2 目录>/include"
python tests/check_layout.py --game "<游戏目录>"
```

自动通关测试会另外编译一个不含 Steam 接口的程序，在隐藏窗口里用游戏文件的副本运行。日志和截图在 `build/headless/`，检查范围见[测试](docs/TESTING.md)：

```powershell
python tests/headless/build.py --game "<游戏目录>" --sdl2 "<SDL2 目录>"
python tests/headless/run.py --game "<游戏目录>"
```

## 参与翻译

译文在 `locales/zh-CN/`：`dialogue.tsv` 是对话和日志，`ui.tsv` 是界面文字，`subtitles.tsv` 是语音字幕。对话原文属于游戏数据，表里只有散列。译名见[名词表](docs/GLOSSARY.md)，引擎改动和格式见[技术记录](docs/TECHNICAL.md)，游戏内检查步骤见[测试](docs/TESTING.md)。反馈问题时请附截图和所在场景。

## 许可与致谢

- `engine/` 是对 Strife: Veteran Edition 源码的改动，使用 [GPL v2](engine/COPYING.txt)。原版源码来自 Night Dive Studios 和 Chocolate Doom 的贡献者。
- 其他代码使用 [MIT 许可](LICENSE)，译文使用 [CC BY-SA 4.0](LICENSE-translations.md)。
- 中文字形来自思源黑体，LOGO 里的“老兵版”来自思源宋体，都使用 SIL Open Font License 1.1。
- 游戏及其素材的权利归原权利人所有。
