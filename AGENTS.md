# AGENTS.md

本仓库是「小四弦 UGO」的 Gizlet 商店打包工程。任何自动化代理在本仓库工作前先读本文件。

## 项目事实

- 应用：小四弦 UGO（英文商店名 UGO: Ukulele Simulator），C11 + SDL2 + SDL2_ttf。
- 目标：Gizlet/质子 OS，`aarch64-unknown-linux-gnu`，tier `lite`，入口 `bin/UGO`。
- 商店 ID 永久为 `io.gizlet.ugoukulele`，不得更改。
- 版本只写在 `gizlet.toml` 的 `version`，纯 `X.Y.Z`，不带 `-dev` 后缀；CI 会在 runner 内改写开发版号，不要提交 CI 改写结果。
- 1.1.0 应用内界面保持中文；不要在未确认前引入半成品英文 i18n。

## 常用命令

```bash
./scripts/dev.sh build     # 编译 build/UGO
./scripts/dev.sh test      # 编译检查（CI 的测试步骤）
./scripts/dev.sh package   # 编译并生成 dist/*.gzl
python3 /path/to/gizlet-skill/skills/gizlet-dev/scripts/check-project.py .
```

交叉编译通过 `SYSROOT` 指定 ARM64 SDL2 sysroot；ARM64 原生环境使用系统 `libsdl2-dev`，SDL2_ttf 使用 `vendor/aarch64` 内随包版本。

## 必须保持的运行时约定

- 只读资源（`assets/`、`songs/`）基于 `GIZLET_APP_DIR` 或可执行文件目录定位。
- 日志、按键校准等可写数据只能写 `GIZLET_SAVE_DIR`；无该变量时才回退当前目录（旧绿色包）。
- `GIZLET_SWAP_AB` 只影响默认 A/B 映射；用户已保存的校准文件优先。
- 渲染逻辑分辨率固定 640×480，靠 `SDL_RenderSetLogicalSize` 缩放，不要写死物理分辨率。
- `.gzl` 根目录必须恰好包含一份 `manifest.json` 和一份 `CHECKSUMS`；`CHECKSUMS` 使用 `<sha256>  <path>` 两行空格格式、LF 换行，并覆盖除自身外全部文件（含 manifest）。

## 发布边界

- 建仓、推送、打 tag、创建 Release、商店提交等外部可见操作，必须先向作者展示完整物料并获得明确确认。
- 不要在 `gizlet.toml` 同时设置 `hosted` 与 GitHub Actions 发布；本项目走 GitHub Actions。
- 商店图必须使用 `store/` 内作者定稿版本；图标单一来源，不自行增加圆角或深浅两套图标。
- 截图必须是同一中文界面语言的真实程序画面；放大图仅为占位，正式版优先用高分辨率重渲或真机截图替换。

## 代码风格

- 保持现有单通道摇杆原始编号 + `keymap.txt` 可校准方案，不擅自换成 SDL GameController 映射。
- 改动按键、存档、退出组合后，同步更新 `store/about.zh-CN.md`、`gizlet.toml` 的 `[[controls]]` 与 `assets/keymap.default.txt`。
- 提交信息使用简短中文或英文均可，但一个提交只做一类改动。
