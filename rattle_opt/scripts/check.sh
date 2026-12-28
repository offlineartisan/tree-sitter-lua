#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
RATTLE_OPT="$ROOT/rattle_opt"
CACHE="${RATTLE_BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}"

echo "=== 1. Rattle proof verification & bridge build ==="
(
  cd "$RATTLE_OPT"
  bazel test --disk_cache="$CACHE" --local_resources=cpu=4 --nocache_test_results //...
  bazel build --disk_cache="$CACHE" --local_resources=cpu=4 //:tree_sitter_lua_bridge //:libtree_sitter_lua_rattle.so
)

mkdir -p "$RATTLE_OPT/build"
cp -f "$RATTLE_OPT/bazel-bin/libtree_sitter_lua_rattle.so" "$RATTLE_OPT/build/"

echo "=== 2. Direct C FFI parity check ==="
gcc -O3 -std=c99 -Wall -Wextra -I"$ROOT/src" -I"$RATTLE_OPT/include" \
  "$RATTLE_OPT/c_harness/test_rattle_ffi.c" "$ROOT/src/scanner.c" \
  -L"$RATTLE_OPT/build" -Wl,-rpath,"$RATTLE_OPT/build" -ltree_sitter_lua_rattle \
  -o "$RATTLE_OPT/build/test_rattle_ffi"
"$RATTLE_OPT/build/test_rattle_ffi"

echo "=== 3. dup_scan check ==="
python3 /home/offlineartisan/rattle/docs/dsp/tools/dup_scan.py --min 2 --extra "$RATTLE_OPT"

echo "=== 4. tree-sitter corpus test ==="
(cd "$ROOT" && tree-sitter test)

echo "ALL CHECKS PASSED"
