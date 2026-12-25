#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$REPO_ROOT"

STRICT=1
OUT_DIR="/tmp/bigint_coverage"
BUILD_DIR="/tmp/bigint_cov_build"
KEEP_BUILD=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --no-fail)
            STRICT=0
            shift
            ;;
        --out-dir)
            OUT_DIR="$2"
            shift 2
            ;;
        --build-dir)
            BUILD_DIR="$2"
            shift 2
            ;;
        --keep-build)
            KEEP_BUILD=1
            shift
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 2
            ;;
    esac
done

# Match GCC and gcov versions cleanly
if command -v g++-14 >/dev/null 2>&1 && command -v gcc-14 >/dev/null 2>&1 && command -v gcov-14 >/dev/null 2>&1; then
    CXX_BIN="g++-14"
    CC_BIN="gcc-14"
    GCOV_BIN="gcov-14"
else
    CXX_BIN="g++"
    CC_BIN="gcc"
    GCOV_BIN="gcov"
fi

if command -v gcovr >/dev/null 2>&1; then
    GCOVR_BIN="gcovr"
elif [ -x "$HOME/.local/bin/gcovr" ]; then
    GCOVR_BIN="$HOME/.local/bin/gcovr"
else
    echo "ERROR: gcovr not found. Install with: pip3 install --user --break-system-packages gcovr" >&2
    exit 1
fi

echo "=========================================================="
echo "    CPP-BigInt Line & Branch Coverage Report              "
echo "=========================================================="
echo "Arch:   $(uname -m)"
echo "CXX:    $($CXX_BIN --version | head -n 1)"
echo "GCOV:   $GCOV_BIN"
echo "GCOVR:  $($GCOVR_BIN --version | head -n 1)"
echo "=========================================================="

rm -rf "$BUILD_DIR" "$OUT_DIR"
mkdir -p "$OUT_DIR"

cmake -B "$BUILD_DIR" -S "$REPO_ROOT" \
    -DCMAKE_CXX_COMPILER="$CXX_BIN" \
    -DCMAKE_C_COMPILER="$CC_BIN" \
    -DCMAKE_CXX_STANDARD=23 \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_CXX_FLAGS="--coverage -O0 -g" \
    -DCMAKE_C_FLAGS="--coverage -O0 -g" \
    -DCMAKE_EXE_LINKER_FLAGS="--coverage" \
    -DCMAKE_SHARED_LINKER_FLAGS="--coverage" \
    -DBIGINT_BUILD_BENCHMARKS=OFF >/dev/null

cmake --build "$BUILD_DIR" -j"$(nproc)" >/dev/null

echo ">>> Running bigint_test and c_api_test..."
LD_LIBRARY_PATH="$BUILD_DIR" "$BUILD_DIR/bigint_test" >/dev/null
LD_LIBRARY_PATH="$BUILD_DIR" "$BUILD_DIR/c_api_test" >/dev/null

# Use relative regex filters so paths containing "C++" do not break regex matching
GCOVR_BASE_ARGS=(
    --root "$REPO_ROOT"
    --filter 'include/numeric/'
    --filter 'src/c_api\.cpp'
    --gcov-executable "$GCOV_BIN"
    --gcov-ignore-parse-errors=negative_hits.warn_once_per_file
    --exclude-throw-branches
    --exclude-unreachable-branches
    --exclude-lines-by-pattern '^\s*assert\s*\('
    --merge-lines
    --merge-mode-functions=merge-use-line-min
)

"$GCOVR_BIN" \
    "${GCOVR_BASE_ARGS[@]}" \
    --txt-metric line \
    --print-summary \
    "$BUILD_DIR" \
    > "$OUT_DIR/coverage_lines.txt"

"$GCOVR_BIN" \
    "${GCOVR_BASE_ARGS[@]}" \
    --txt-metric branch \
    --txt "$OUT_DIR/coverage_branches.txt" \
    --json "$OUT_DIR/coverage.json" \
    "$BUILD_DIR" \
    > /dev/null

echo ""
echo "=== LINE COVERAGE (per file) ==="
cat "$OUT_DIR/coverage_lines.txt"
echo ""
echo "=== BRANCH COVERAGE (per file) ==="
cat "$OUT_DIR/coverage_branches.txt"

if [ "$STRICT" -eq 1 ]; then
    echo ""
    echo ">>> Checking thresholds: Line >= 95%, Branch >= 95%..."
    "$GCOVR_BIN" \
        "${GCOVR_BASE_ARGS[@]}" \
        --fail-under-line 95 \
        --fail-under-branch 95 \
        --print-summary \
        "$BUILD_DIR" >/dev/null
    echo "[PASS] Line >= 95% and Branch >= 95%!"
fi

if [ "$KEEP_BUILD" -eq 0 ]; then
    rm -rf "$BUILD_DIR"
fi
