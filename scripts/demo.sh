#!/usr/bin/env bash
# Live demonstration for the presentation (CSC447 Project 3).
#   ./scripts/demo.sh [image.ppm] [filter]
# Runs the sequential and the OpenMP version on the same input, shows that the
# outputs are identical, then repeats with different thread counts.
set -euo pipefail
cd "$(dirname "$0")/.."

IMG=${1:-images/uhd_3840x2160.ppm}
FLT=${2:-blur}
OUT=results/demo
mkdir -p "$OUT"
[ -x bin/imgfilter ] || make

echo "=== 1. Sequential baseline ==="
./bin/imgfilter -i "$IMG" -o "$OUT/${FLT}_seq.ppm" -f "$FLT" -m seq
echo
echo "=== 2. OpenMP parallel for, 4 threads (row division) ==="
./bin/imgfilter -i "$IMG" -o "$OUT/${FLT}_par4.ppm" -f "$FLT" -m par -t 4
echo
echo "=== 3. Output agreement (every pixel, including borders) ==="
./bin/imgcmp "$OUT/${FLT}_seq.ppm" "$OUT/${FLT}_par4.ppm"
echo
echo "=== 4. Changing the worker count ==="
for t in 1 2 4 8; do
  printf "threads=%-2s " "$t"
  ./bin/imgfilter -i "$IMG" -o "$OUT/${FLT}_par$t.ppm" -f "$FLT" -m par -t "$t" \
    | grep -E '^filter +:.*s ' | sed 's/^filter *: //'
  ./bin/imgcmp "$OUT/${FLT}_seq.ppm" "$OUT/${FLT}_par$t.ppm" | sed 's/^/           /'
done
echo
echo "=== 5. Tile division (128x128 tiles), 8 threads ==="
./bin/imgfilter -i "$IMG" -o "$OUT/${FLT}_tiles8.ppm" -f "$FLT" -m par -t 8 -s tiles -T 128 \
  | grep -E '^(version|filter +:.*s )'
./bin/imgcmp "$OUT/${FLT}_seq.ppm" "$OUT/${FLT}_tiles8.ppm"

if python3 -c "import PIL" 2>/dev/null; then
  python3 scripts/imgtool.py topng "$IMG" "$OUT/input.png" >/dev/null
  python3 scripts/imgtool.py topng "$OUT/${FLT}_par4.ppm" "$OUT/${FLT}_output.png" >/dev/null
  echo; echo "PNG copies for viewing: $OUT/input.png  $OUT/${FLT}_output.png"
fi
