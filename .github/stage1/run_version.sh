#!/usr/bin/env bash
set -euo pipefail

LEG=$1
VERSION=$2
KERNEL=$3
CONFIG=$4
BUILD=build-$VERSION
RESULTS=results/$VERSION

PYTHON=python3
[ "${RUNNER_OS:-}" = "Windows" ] && PYTHON=python

mkdir -p "$RESULTS"
if [ "$CXX_BIN" = "cl" ]; then (cl 2>&1 || true) | sed -n 1p; else "$CXX_BIN" --version | sed -n 1p; fi | tee "$RESULTS/compiler.txt"
EXPECTED=$VERSION
[ "$CXX_BIN" = "cl" ] && EXPECTED=19.${VERSION#14.}
if ! grep -qE "(^|[^0-9.])${EXPECTED//./\\.}([^0-9]|$)" "$RESULTS/compiler.txt"; then
  echo "expected compiler version $EXPECTED" >&2
  exit 1
fi

cmake -S . -B "$BUILD" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER="$CXX_BIN" \
  -DCMAKE_C_COMPILER="$C_BIN" \
  -DSIMDJSON_DEVELOPER_MODE=ON \
  -DSIMDJSON_COMPETITION=ON \
  -DSIMDJSON_GOOGLE_BENCHMARKS=OFF \
  -DSIMDJSON_SKIPUTF8VALIDATION=ON \
  -DBUILD_SHARED_LIBS=OFF
cmake --build "$BUILD" --target parse -v
$PYTHON -B .github/stage1/find_worst_values.py --build "$BUILD" --results "$RESULTS" --leg "$LEG-$VERSION" --kernel "$KERNEL" --config "$CONFIG"
