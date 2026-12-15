#!/bin/sh
# The offline suite never downloads data or fabricates trained parameters.
set -eu
base=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
cd "$base/src"
mkdir -p build
set --
if [ -s build/Network.h ]; then
  set -- -DTEST_WITH_NETWORK
  echo 'AmpScribe | core and trained inference tests'
elif [ "${REQUIRE_NETWORK:-0}" = 1 ]; then
  echo 'Trained inference requested. Run sh ./train.sh first.' >&2
  exit 1
else
  echo 'AmpScribe | DSP, analyzer, calibration and state tests'
  echo 'No build/Network.h. Skipping trained inference only. See README.md.'
fi
for entry in test test_trace test_advanced test_circuits; do
  "${CXX:-g++}" -O3 -std=c++17 "$@" "$entry.cpp" -o "build/$entry"
  "./build/$entry"
done
