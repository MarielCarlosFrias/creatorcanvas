#!/usr/bin/env bash
# Build + deploy an offline macOS .app/.dmg. Requires Qt6 + macdeployqt + Xcode.
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${1:-$PROJECT_DIR/build/macos-release}"
OUTPUT_DIR="${2:-$BUILD_DIR}"
QT_BIN_DIR="${QT_BIN_DIR:-}"

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "macOS packaging must run on macOS; cannot validate on this host." >&2
    exit 1
fi

MACDEPLOYQT="${MACDEPLOYQT:-}"
if [[ -z "$MACDEPLOYQT" ]]; then
    if [[ -n "$QT_BIN_DIR" && -x "$QT_BIN_DIR/macdeployqt" ]]; then
        MACDEPLOYQT="$QT_BIN_DIR/macdeployqt"
    elif command -v macdeployqt >/dev/null 2>&1; then
        MACDEPLOYQT="$(command -v macdeployqt)"
    else
        echo "macdeployqt not found; set QT_BIN_DIR or MACDEPLOYQT." >&2
        exit 1
    fi
fi

CMAKE_PREFIX_PATH="${CMAKE_PREFIX_PATH:-}"
CMAKE_ARGS=(
    -S "$PROJECT_DIR"
    -B "$BUILD_DIR"
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$BUILD_DIR/bin"
    -DCMAKE_MACOSX_BUNDLE=ON
    -DCC_MINIPAINT_SOURCE_DIR=OFF
    -DCC_MINIPAINT_BUILD_TESTS=OFF
    -DCC_BUILD_TESTS=OFF
    -DCC_WARNINGS_AS_ERRORS=ON
)
if [[ -n "$CMAKE_PREFIX_PATH" ]]; then
    CMAKE_ARGS+=(-DCMAKE_PREFIX_PATH="$CMAKE_PREFIX_PATH")
fi

cmake "${CMAKE_ARGS[@]}"
cmake --build "$BUILD_DIR" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}" --config Release

APP="$BUILD_DIR/bin/CreatorCanvas.app"
if [[ ! -d "$APP" ]]; then
    APP="$BUILD_DIR/CreatorCanvas.app"
fi
if [[ ! -d "$APP" ]]; then
    echo "CreatorCanvas.app was not produced." >&2
    exit 1
fi

# Point runtime ONNX lookup at bundled Frameworks when the macOS runtime exists.
FRAMEWORKS="$APP/Contents/Frameworks"
mkdir -p "$FRAMEWORKS"
for onnx in \
    "$PROJECT_DIR/3rdparty/onnxruntime/lib/libonnxruntime.dylib" \
    "$PROJECT_DIR/3rdparty/onnxruntime/lib/libonnxruntime.1.19.0.dylib"; do
    if [[ -f "$onnx" || -L "$onnx" ]]; then
        cp -a "$onnx" "$FRAMEWORKS/"
        cp -a "$PROJECT_DIR/3rdparty/onnxruntime/lib/"*.dylib "$FRAMEWORKS/" 2>/dev/null || true
        break
    fi
done

"$MACDEPLOYQT" "$APP" -always-overwrite

if command -v install_name_tool >/dev/null 2>&1 && [[ -f "$FRAMEWORKS/libonnxruntime.dylib" ]]; then
    install_name_tool -add_rpath "@loader_path/../Frameworks" "$APP/Contents/MacOS/CreatorCanvas" 2>/dev/null || true
fi

if command -v codesign >/dev/null 2>&1; then
    # Ad-hoc local signature only. No Developer ID + notarization are claimed.
    codesign --force --deep --sign - "$APP"
fi

mkdir -p "$OUTPUT_DIR"
if command -v hdiutil >/dev/null 2>&1; then
    DMG="$OUTPUT_DIR/CreatorCanvas-0.3.0-macOS.dmg"
    rm -f "$DMG"
    hdiutil create -volname CreatorCanvas -srcfolder "$APP" -ov -format UDZO "$DMG"
    echo "macOS DMG: $DMG"
else
    echo "macOS app: $APP (hdiutil unavailable; DMG not created)"
fi
