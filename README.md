# 小四弦 UGO · UGO: Ukulele Simulator

专为 R36S/R36H 等开源竖版掌机做的尤克里里模拟器，C + SDL2 原生程序，面向 Gizlet（质子 OS）商店打包为 `aarch64-unknown-linux-gnu` lite `.gzl`。

- 商店 ID：`io.gizlet.ugoukulele`
- 当前版本：`1.1.0`
- 商店分类：游戏 → 休闲 / 模拟
- 界面语言：1.1.0 为中文；商店详情页提供中英双语。应用内英文 i18n 计划在 1.2.0。

## 目录结构

```
gizlet.toml              Gizlet 商店与打包清单（唯一版本来源）
manifest 由打包脚本生成，不手工维护
src/                     C 源码（main/ui/audio/chords/follow/song）
assets/                  字体、默认按键表、使用说明
songs/                   内置 JSON 曲谱
store/                   图标、封面、截图、中英文 about 与文案总档
vendor/aarch64/          随包携带的 SDL2_ttf 头文件与预编译库
scripts/
  build.sh               交叉/原生编译 build/UGO
  make_gzl.py            生成 manifest.json、CHECKSUMS 与 dist/*.gzl
  dev.sh                 Gizlet 约定入口：build / test / package
.github/workflows/       GitHub Actions 开发版/稳定版发布
```

## 本地构建

云主机交叉编译（需要 `gcc-aarch64-linux-gnu` 与 ARM64 SDL2 sysroot）：

```bash
export SYSROOT=/path/to/aarch64-sysroot
./scripts/build.sh
```

在 ARM64 机器（或 `ubuntu-24.04-arm` CI）上原生编译时，安装系统 SDL2 开发包后直接执行：

```bash
sudo apt-get install -y build-essential libsdl2-dev
./scripts/build.sh
```

## 打包 .gzl

```bash
./scripts/dev.sh package
# 产物：
# dist/io.gizlet.ugoukulele-1.1.0-aarch64-unknown-linux-gnu-lite.gzl
```

`.gzl` 是 ZIP：根目录恰好一份 `manifest.json` 和 `CHECKSUMS`，入口为 `bin/UGO`，SDL2_ttf 位于 `lib/`（二进制 RUNPATH 为 `$ORIGIN/../lib`）。SDL2、FreeType、libc 等由 Gizlet runtime 提供，不重复打包。

## Gizlet 运行时适配

- `GIZLET_APP_DIR`：包根目录。字体、曲谱等只读资源从这里读取。
- `GIZLET_SAVE_DIR`：唯一可写目录。`run.log`、机内校准生成的 `keymap.txt` 都写在这里；不存在时回退到程序目录（旧 ArkOS 绿色包行为）。
- `GIZLET_SWAP_AB`：为真时交换物理 B0/B1 对应的逻辑 A/B。用户机内校准文件优先于默认值。
- 显示：Gizlet 下全屏，内部固定 640×480 逻辑分辨率并由 SDL 等比缩放；桌面调试保持 640×480 窗口。

## 操作

左摇杆选和弦，右摇杆扫弦，ABXY 拨 4/3/2/1 弦；L1 切换 A/B 和弦组，R1 开关节拍器，L2/R2 翻页；Select 切换昼夜主题，Start 打开说明；Select+Start 同按退出。详见 `store/about.zh-CN.md`。

## 发布流程（GitHub Actions）

1. 推送 `main`：自动生成 `1.1.0-dev.N` 开发版到商店 dev 通道，仅用于真机测试。
2. 真机验证显示、声音、手柄、A/B 互换、中文、存档与退出。
3. 验证通过后在对应提交打 tag `v1.1.0` 并推送，发布稳定版。

建仓、公开/私有、LICENSE 与正式推送均需作者确认后执行。

## 网页试玩

本项目是直接访问掌机摇杆、手柄、音频与麦克风的原生 SDL2 程序，不提供 wasm32 网页试玩包；目标平台为 Gizlet 掌机 runtime。

## 版权

程序代码与商店视觉由作者影像大舌头保留权利；随包文泉驿微米黑按 Apache-2.0 许可分发，见 `ASSETS.md` 与 `licenses/`。内置曲谱仅用于个人学习。
