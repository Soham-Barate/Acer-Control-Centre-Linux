#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$PROJECT_DIR/build"

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"
qmake6 "$PROJECT_DIR/AcerControlCenter.pro"
make -j"$(nproc)"
QT_QPA_PLATFORM=offscreen "$BUILD_DIR/tests/acer-cc-tests" -v2
