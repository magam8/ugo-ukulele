#!/usr/bin/env bash
# 编译小四弦 UGO。
# - 交叉编译（x86 主机 + aarch64 交叉编译器）：export SYSROOT=/path/to/arm64-sysroot
# - ARM64 原生（Gizlet CI / arm runner）：安装 libsdl2-dev 后直接运行，
#   SDL2_ttf 使用 vendor/aarch64 内随包的预编译库与头文件。
set -euo pipefail
cd "$(dirname "$0")/.."

CC_BIN=""
if [ -n "${SYSROOT:-}" ]; then
  # 指定 ARM64 sysroot 时按交叉编译处理（可用 CROSS_CC 覆盖编译器）。
  CC_BIN="${CROSS_CC:-aarch64-linux-gnu-gcc}"
elif [ -n "${CC:-}" ]; then
  # 原生构建（含 ARM64 CI）尊重环境里的 CC。
  CC_BIN="$CC"
elif [ "$(uname -m)" != "aarch64" ] && command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
  CC_BIN=aarch64-linux-gnu-gcc
else
  CC_BIN=cc
fi

mkdir -p build

SRCS=(src/*.c)
CFLAGS=(-O2 -std=gnu11 -D_GNU_SOURCE -Wall)
# SDL2 系统库的间接依赖（X11/ALSA/Pulse 等）由目标运行时提供，
# 交叉链接期不要求 sysroot 内存在这些库。
LDFLAGS=(-Wl,--allow-shlib-undefined)
LIBS=()

if [ -n "${SYSROOT:-}" ]; then
  # 源码用 <SDL2/SDL.h>，SDL_ttf.h 内部用 <SDL.h>，两层 include 都要给。
  CFLAGS+=(-I"$SYSROOT/include" -I"$SYSROOT/include/SDL2")
  LDFLAGS+=(-L"$SYSROOT/lib/aarch64-linux-gnu" '-Wl,-rpath,$ORIGIN/../lib')
  LIBS+=(-lSDL2_ttf -lSDL2 -lm -ldl -lpthread)
else
  # 原生 ARM64：SDL2 来自系统，SDL2_ttf 用仓库 vendor 版本（运行时随包发布）。
  if command -v pkg-config >/dev/null 2>&1; then
    SDL_CFLAGS="$(pkg-config --cflags sdl2 2>/dev/null || true)"
    # shellcheck disable=SC2206
    CFLAGS+=($SDL_CFLAGS)
  fi
  CFLAGS+=(-I/usr/include -I/usr/include/SDL2 -Ivendor/aarch64/include)
  LDFLAGS+=('-Wl,-rpath,$ORIGIN/../lib')
  LIBS+=(vendor/aarch64/lib/libSDL2_ttf-2.0.so.0.14.1 -lSDL2 -lm -ldl -lpthread)
fi

echo "[build] $CC_BIN ${CFLAGS[*]} ${SRCS[*]}"
"$CC_BIN" "${CFLAGS[@]}" "${SRCS[@]}" -o build/UGO "${LDFLAGS[@]}" "${LIBS[@]}"

file build/UGO || true
echo "[build] OK -> build/UGO"
