#!/bin/sh
# Produce local ZIP + checksum only. No publication, tags, or credential access.
set -eu
base=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
cd "$base"
if [ "$#" -ne 0 ]; then
  echo 'Usage: sh ./package.sh' >&2
  exit 2
fi
python3 tools/package.py --preflight
# Only bootstrap the disposable, GitHub-hosted Linux runner on a release tag.
# Local development and self-hosted machines keep their own system setup.
if [ -n "${RELEASE_TAG:-}" ] && [ "${GITHUB_ACTIONS:-}" = true ] &&
   [ "${RUNNER_ENVIRONMENT:-}" = github-hosted ]; then
  if [ "${RUNNER_OS:-}/${RUNNER_ARCH:-}" != Linux/X64 ]; then
    echo 'Use an ubuntu-24.04 x64 runner for the Windows cross-build.' >&2
    exit 2
  fi
  python3 -c 'import sys; sys.exit(0 if sys.version_info[:2] == (3,12) else "Use Python 3.12")'
  if ! command -v pandoc >/dev/null || ! fc-match 'Noto Sans CJK JP' | grep -q 'Noto Sans CJK JP'; then
    sudo -n apt-get update
    sudo -n apt-get install -y --no-install-recommends pandoc fontconfig fonts-noto-cjk
  fi
  python3 -m pip install --disable-pip-version-check --no-cache-dir --only-binary=:all: \
    --require-hashes --target build/release-tools --upgrade -r tools/release-linux.txt
  export PYTHONPATH="$base/build/release-tools"
  export ZIG="$PYTHONPATH/ziglang/zig"
  if command -v google-chrome >/dev/null; then
    export CHROMIUM="$(command -v google-chrome)"
  elif ! command -v chromium >/dev/null; then
    python3 -m playwright install --only-shell chromium
  fi
fi
sh ./test.sh
python3 docs/tools/check.py
sh ./build.sh
if [ -n "${CHROMIUM:-}" ]; then
  python3 docs/tools/build.py --pdf --browser "$CHROMIUM"
else
  python3 docs/tools/build.py --pdf
fi
python3 tools/package.py
python3 tools/package.py --check
