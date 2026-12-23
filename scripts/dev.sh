#!/usr/bin/env bash
# Gizlet 约定入口：scripts/dev.sh <run|build|test|package> [target]
set -euo pipefail
cd "$(dirname "$0")/.."

cmd="${1:-}"
case "$cmd" in
  build)
    ./scripts/build.sh
    ;;
  test)
    # 当前为纯 C 工程，测试步骤先做严格编译检查。
    ./scripts/build.sh
    ;;
  package)
    ./scripts/build.sh
    python3 scripts/make_gzl.py
    ;;
  run)
    if [ "$(uname -m)" = "aarch64" ] && [ -x build/UGO ]; then
      exec ./build/UGO
    fi
    echo "当前主机不是 aarch64 或尚未编译；请在 Gizlet 真机运行 dist/*.gzl，或用 ARM64 环境执行。" >&2
    exit 0
    ;;
  *)
    echo "用法: ./scripts/dev.sh {run|build|test|package}" >&2
    exit 2
    ;;
esac
