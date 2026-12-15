#!/bin/sh
# Offline. Run lab/corpus.py before this. Test recordings never enter train.py.
set -eu
mkdir -p build
"${CXX:-g++}" -O3 -std=c++17 examples.cpp -o build/examples
python3 parts.py "$@"
