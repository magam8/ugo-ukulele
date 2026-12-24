#!/usr/bin/env python3
"""把 build/UGO 与运行时资源打成 Gizlet .gzl（ZIP）。

包结构：
  manifest.json
  CHECKSUMS
  icon.png
  bin/UGO
  lib/libSDL2_ttf-2.0.so.0[.14.1]
  assets/...  songs/...  keymap.txt
  LICENSE  ASSETS.md

规则（见 gizlet skill desktop-packages 文档与 check-project.py）：
- CHECKSUMS 为 "<sha256>  <path>" 行、LF 换行，覆盖除自身外全部文件（含 manifest）。
- 入口 bin/UGO 带可执行位；不写目录条目，路径全部相对包根、使用 / 分隔。
"""
from __future__ import annotations

import hashlib
import json
import stat
import tomllib
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"
TARGET = "aarch64-unknown-linux-gnu"
TIER = "lite"
ENTRY = "bin/UGO"
TTF_REAL = "libSDL2_ttf-2.0.so.0.14.1"
TTF_SONAME = "libSDL2_ttf-2.0.so.0"


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def collect_files() -> list[tuple[Path, str, int]]:
    """返回 (本地路径, 包内路径, unix 权限位)。"""
    items: list[tuple[Path, str, int]] = []

    exe = ROOT / "build" / "UGO"
    if not exe.is_file():
        raise SystemExit("缺少 build/UGO，请先运行 scripts/build.sh")
    items.append((exe, ENTRY, 0o755))

    # Gizlet 本地启动器/桌面快捷方式从解包目录根读取 icon.png；
    # 商店网页素材仍使用 gizlet.toml 中的 store/icon.png。
    store_icon = ROOT / "store" / "icon.png"
    if store_icon.is_file():
        items.append((store_icon, "icon.png", 0o644))

    ttf = ROOT / "vendor" / "aarch64" / "lib" / TTF_REAL
    if not ttf.is_file():
        raise SystemExit(f"缺少 {ttf}")
    # 动态链接按 SONAME 查找；同时放真实版本文件和 SONAME 名（均为普通文件，避免 ZIP 软链兼容问题）。
    items.append((ttf, f"lib/{TTF_REAL}", 0o644))
    items.append((ttf, f"lib/{TTF_SONAME}", 0o644))

    for directory in ("assets", "songs"):
        base = ROOT / directory
        if not base.is_dir():
            continue
        for path in sorted(p for p in base.rglob("*") if p.is_file()):
            arc = path.relative_to(ROOT).as_posix()
            items.append((path, arc, 0o644))

    # 包根默认按键表：代码在没有用户存档时回退读取 keymap.txt。
    default_keymap = ROOT / "assets" / "keymap.default.txt"
    if default_keymap.is_file():
        items.append((default_keymap, "keymap.txt", 0o644))

    for name in ("LICENSE", "ASSETS.md"):
        path = ROOT / name
        if path.is_file():
            items.append((path, name, 0o644))

    # 包内路径去重（assets 下若已有 keymap.txt 不覆盖根映射）。
    seen: set[str] = set()
    unique: list[tuple[Path, str, int]] = []
    for src, arc, mode in items:
        if arc in seen:
            continue
        seen.add(arc)
        unique.append((src, arc, mode))
    return unique


def main() -> None:
    spec = tomllib.loads((ROOT / "gizlet.toml").read_text(encoding="utf-8"))
    app_id = spec["id"]
    version = spec["version"]
    name = spec.get("name", "UGO")

    permissions = spec.get("permissions", [])
    background = spec.get("background", [])
    packages = spec.get("packages", [])
    pkg_spec = next(
        (p for p in packages if p.get("target") == TARGET and p.get("tier") == TIER),
        {"entry": ENTRY},
    )
    entry = pkg_spec.get("entry", ENTRY)

    files = collect_files()

    manifest = {
        "schema": 2,
        "kind": spec.get("kind", "app"),
        "id": app_id,
        "name": name,
        "version": version,
        "runtime": spec.get("runtime", 1),
        "target": TARGET,
        "tier": TIER,
        "entry": entry,
        "permissions": permissions,
        "background": background,
    }
    manifest_bytes = (json.dumps(manifest, indent=2, ensure_ascii=False) + "\n").encode("utf-8")

    # 先算各载荷文件哈希，再算 manifest，最后生成 CHECKSUMS（不含 CHECKSUMS 自身）。
    payload_hashes: dict[str, str] = {}
    for src, arc, _mode in files:
        payload_hashes[arc] = sha256_bytes(src.read_bytes())

    lines = [f"{sha256_bytes(manifest_bytes)}  manifest.json"]
    for arc in sorted(payload_hashes):
        lines.append(f"{payload_hashes[arc]}  {arc}")
    checksum_bytes = ("\n".join(lines) + "\n").encode("utf-8")

    DIST.mkdir(exist_ok=True)
    out = DIST / f"{app_id}-{version}-{TARGET}-{TIER}.gzl"
    if out.exists():
        out.unlink()

    with zipfile.ZipFile(out, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for arc, data in (("manifest.json", manifest_bytes), ("CHECKSUMS", checksum_bytes)):
            info = zipfile.ZipInfo(arc)
            info.create_system = 3
            info.external_attr = (0o644 | stat.S_IFREG) << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            zf.writestr(info, data)
        for src, arc, mode in files:
            info = zipfile.ZipInfo(arc)
            info.create_system = 3
            info.external_attr = ((mode | stat.S_IFREG) << 16)
            info.compress_type = zipfile.ZIP_DEFLATED
            zf.writestr(info, src.read_bytes())

    print(f"[package] {out.relative_to(ROOT)}  ({out.stat().st_size} bytes)")
    print(f"[package] {len(files) + 2} entries; manifest {version}")
    print(f"[package] sha256 {sha256_bytes(out.read_bytes())}")


if __name__ == "__main__":
    main()
