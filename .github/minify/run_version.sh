#!/usr/bin/env bash
set -euo pipefail

LEG=$1
VERSION=$2
KERNEL=$3
RESULTS=results/$VERSION

PYTHON=python3
[ "${RUNNER_OS:-}" = "Windows" ] && PYTHON=python

ROOT=$(pwd -W 2>/dev/null || pwd)

mkdir -p "$RESULTS"
if [ "$CXX_BIN" = "cl" ]; then (cl 2>&1 || true) | sed -n 1p; else "$CXX_BIN" --version | sed -n 1p; fi | tee "$RESULTS/compiler.txt"
EXPECTED=$VERSION
[ "$CXX_BIN" = "cl" ] && EXPECTED=19.${VERSION#14.}
if ! grep -qE "(^|[^0-9.])${EXPECTED//./\\.}([^0-9]|$)" "$RESULTS/compiler.txt"; then
  echo "expected compiler version $EXPECTED" >&2
  exit 1
fi

if [ "${HARNESS:-minify_ab}" = simdjson ]; then
  export CPM_SOURCE_CACHE=$ROOT/cpm
  for TREE in baseline candidate; do
    cmake -S "trees/$TREE" -B "build-$VERSION-$TREE" -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_COMPILER="$CXX_BIN" \
      -DCMAKE_C_COMPILER="$C_BIN" \
      -DBUILD_SHARED_LIBS=OFF \
      -DSIMDJSON_DEVELOPER_MODE=ON \
      -DSIMDJSON_COMPETITION=OFF
    cmake --build "build-$VERSION-$TREE" --target bench_parse_call
  done
  exec $PYTHON -B .github/minify/run_simdjson_bench.py --baseline "build-$VERSION-baseline" --candidate "build-$VERSION-candidate" \
    --results "$RESULTS" --leg "$LEG-$VERSION" --kernel "$KERNEL" --rounds "$ROUNDS"
fi

for TREE in baseline candidate jsonifier; do
  SOURCE=$ROOT/trees/$TREE
  [ "$TREE" = jsonifier ] && SOURCE=
  cmake -S .github/minify -B "build-$VERSION-$TREE" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_COMPILER="$CXX_BIN" \
    -DCMAKE_C_COMPILER="$C_BIN" \
    -DBUILD_SHARED_LIBS=OFF \
    -DSIMDJSON_SOURCE_DIR="$SOURCE"
  cmake --build "build-$VERSION-$TREE" --target minify_ab
done
$PYTHON -B .github/minify/run_minify.py --baseline "build-$VERSION-baseline" --candidate "build-$VERSION-candidate" --jsonifier "build-$VERSION-jsonifier" \
  --data data/jsonexamples --results "$RESULTS" --leg "$LEG-$VERSION" --kernel "$KERNEL" --rounds "$ROUNDS"
