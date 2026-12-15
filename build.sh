#!/bin/sh
# Windows x64 cross-build. Run from any directory with a Linux Zig compiler.
set -eu
base=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
case "${1:-ai}" in
  ai|all) ;;
  *) printf 'Usage: %s [ai]\n' "$0" >&2; exit 2 ;;
esac
plugin=AmpScribe.vst3
if [ ! -s "$base/src/build/Network.h" ]; then
  printf '%s\n' 'Run sh ./train.sh first. No trained parameters are distributed. See README.md.' >&2
  exit 1
fi
if [ -z "${ZIG:-}" ] && [ -x "$base/build/toolchain/ziglang/zig" ]; then
  ZIG="$base/build/toolchain/ziglang/zig"
fi
ZIG=${ZIG:-zig}
if ! command -v "$ZIG" >/dev/null 2>&1; then
  printf 'Zig not found. See README.md for installation instructions.\n' >&2
  exit 1
fi
case "$ZIG" in /*) ;; */*) ZIG="$PWD/$ZIG" ;; esac
export ZIG
export ZIG_GLOBAL_CACHE_DIR=${ZIG_GLOBAL_CACHE_DIR:-"$base/build/zig-cache"}
if [ -n "${ARCHIVE_CACHE:-}" ]; then
  ARCHIVE_CACHE=$(CDPATH='' cd -- "$ARCHIVE_CACHE" && pwd)
fi
if [ -n "${ARCHIVE_CACHE:-}" ]; then
  (cd "$base/src" && python3 prepare.py "$ARCHIVE_CACHE")
fi
sh "$base/src/build.sh"
bundle="$base/dist/$plugin/Contents/x86_64-win"
mkdir -p "$bundle"
cp "$base/$plugin" "$bundle/$plugin"
printf 'VST3 bundle %s/dist/%s\n' "$base" "$plugin"
