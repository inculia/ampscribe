#!/bin/sh
# Run from the repository root or any caller directory. No network by default.
set -eu
base=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
case "${1:-}" in
  --fetch) fetch=--fetch ;;
  '') fetch= ;;
  *) printf 'Usage: %s [--fetch]\n' "$0" >&2; exit 2 ;;
esac
if [ "$#" -gt 1 ]; then exit 2; fi
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
export LABDATA="$(realpath -m "${LABDATA:-$base/src/build/corpus}")"
archives="$(realpath -m "${GUITAR_ARCHIVES:-$LABDATA}")"
cd "$base/src"
python3 lab/corpus.py --training --archives "$archives" $fetch
sh generate.sh
python3 train.py --output build/Network.next
mv build/Network.next build/Network.h
sha256sum Network.h build/Network.h
if cmp -s Network.h build/Network.h; then
  echo 'Identical to the committed release model.'
else
  echo 'Training produced different coefficients. The release model is unchanged.' >&2
fi
