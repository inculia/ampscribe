#!/bin/bash
# Offline evaluation. No Git history, downloads or automatic retraining.
set -euo pipefail
cd "$(dirname "$0")"
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
export LABDATA="$(realpath -m "${LABDATA:-../build/corpus}")"
out="$(realpath -m "${1:-../build/measurements}")"
module="$(realpath -m "${VST_MODULE:-../../AmpScribe.vst3}")"
if [[ -e "$out" ]]; then
    echo "Choose a new output directory. Already exists: $out" >&2
    exit 2
fi
if [[ ! -s ../Network.h || ! -s ../build/parts.txt || ! -s ../build/holdout.txt ]]; then
    echo 'Check Network.h, then run generate.sh and generate.sh --test. See README.md.' >&2
    exit 2
fi
if [[ ! -s "$module" || ! -f "$module" ]]; then
    echo 'Build the plug-in or set VST_MODULE to the inner .vst3 file.' >&2
    exit 2
fi
python3 corpus.py --verify
export TT_RESULTS="$out"
raw="$out/raw"
mkdir -p "$raw"
cc=(g++ -O3 -std=c++17)
(
    cd ..
    "${cc[@]}" evaluate.cpp -o "$out/evaluate"
    "$out/evaluate" > "$raw/accuracy-dev.txt"
    "$out/evaluate" --test > "$raw/accuracy-test.txt"
)
lib="$out/ampscribe.so"
"${cc[@]}" -I.. bench.cpp -o "$out/perf"
"${cc[@]}" -shared -fPIC -I.. bridge.cpp -o "$lib"
LAB_PLUGIN="$lib" python3 test_lab.py
python3 probes.py "$lib" "$raw"
python3 noise.py "$lib" "$raw/noise.csv"
python3 rig_probes.py "$raw/external.csv"
python3 noise.py rig "$raw/rig-noise.csv"
python3 gaps.py "$lib" "$raw/gaps.csv"
python3 swap.py "$lib" "$raw/swap.csv"
python3 shortlist.py "$lib" "$raw/shortlist.csv"
python3 compare.py test "$raw/test.csv" ampscribe="$lib"
python3 drop.py test "$raw/test.csv" "$raw/drop-test.csv"
python3 bench.py "$raw/performance.csv" "$out/perf" "$module"
python3 space.py
python3 summary.py
python3 figures.py
printf 'Measurements written to %s\n' "$out"
