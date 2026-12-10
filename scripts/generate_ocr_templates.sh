#!/usr/bin/env bash
# Regenerates resources/ocr/glyphs.bin (embedded OCR glyph templates).
# Requires Qt6 dev packages (Core+Gui) and a C++20 compiler. Fully offline:
# it only renders glyphs with fonts already installed on this machine.
set -euo pipefail
cd "$(dirname "$0")/.."

out="${1:-resources/ocr/glyphs.bin}"
bin="${TMPDIR:-/tmp}/ocr_templategen"

g++ -std=c++20 -fPIC scripts/ocr_templategen.cpp -I src \
    $(pkg-config --cflags Qt6Core Qt6Gui) \
    $(pkg-config --libs Qt6Core Qt6Gui) \
    -o "$bin"

mkdir -p "$(dirname "$out")"
QT_QPA_PLATFORM=offscreen "$bin" "$out"
