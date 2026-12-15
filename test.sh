#!/bin/sh
# All tests run offline, including inference with the shipped model.
set -eu
base=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
python3 "$base/tools/test_package.py"
cd "$base/src"
mkdir -p build
for entry in test test_trace test_advanced test_circuits; do
  "${CXX:-g++}" -O3 -std=c++17 "$entry.cpp" -o "build/$entry"
  "./build/$entry"
done
