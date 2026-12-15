#!/bin/sh
set -eu
cd "$(dirname "$0")"
python3 prepare.py
make -j2 "$@"
