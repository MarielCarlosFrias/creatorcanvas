#!/usr/bin/env bash
# Builds a Linux AppImage. Usage: ./packaging/linux/build_appimage.sh [build-dir]
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${1:-$PROJECT_DIR/build/linux-release}"
APPDIR="$PROJECT_DIR/packaging/AppDir"
STAGING="$BUILD_DIR/staging"

echo "==> Staging CreatorCanvas for AppImage from: $BUILD_DIR"

cmake --build "$BUILD_DIR" --target stage --config Release

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin"
mkdir -p "$APPDIR/usr/lib/creatorcanvas"
mkdir -p "$APPDIR/usr/share/creatorcanvas"
mkdir -p "$APPDIR/usr/share/applications"
mkdir -p "$APPDIR/usr/share/metainfo"
mkdir -p "$APPDIR/usr/share/icons/hicolor/scalable/apps"
mkdir -p "$APPDIR/usr/share/icons/hicolor/256x256/apps"

# 1. Executable
if [ -f "$STAGING/bin/creatorcanvas" ]; then
    install -m 0755 "$STAGING/bin/creatorcanvas" "$APPDIR/usr/bin/creatorcanvas"
else
    install -m 0755 "$BUILD_DIR/bin/CreatorCanvas" "$APPDIR/usr/bin/creatorcanvas"
fi
ln -sf creatorcanvas "$APPDIR/usr/bin/CreatorCanvas"

# The external editor (Image > Edit in MiniPaint) must ship too, or the
# bundled package cannot launch it. linuxdeploy then picks up its SFML
# dependencies automatically (exactly what the DEB does by hand).
if [ -f "$STAGING/bin/minipaint-standalone" ]; then
    install -m 0755 "$STAGING/bin/minipaint-standalone" "$APPDIR/usr/bin/minipaint-standalone"
else
    echo "==> MiniPaint standalone not staged (SFML missing?) - package ships without it"
fi

# 2. ONNX Runtime & dependencies
if [ -d "$STAGING/lib/creatorcanvas" ]; then
    cp -d -r "$STAGING/lib/creatorcanvas/." "$APPDIR/usr/lib/creatorcanvas/"
fi

# 2b. O vendored do ONNX Runtime traz tres copias REAIS de 16 MB
# (libonnxruntime.so, .so.1 e .so.1.19.0). Converter as repetidas em
# hardlinks poupa 32 MB no pacote: o loader resolve o SONAME igualmente e
# o mksquashfs guarda o inode uma unica vez.
if [ -d "$APPDIR/usr/lib/creatorcanvas" ]; then
    python3 - "$APPDIR" <<'PY'
import hashlib
import os
import sys

appdir = sys.argv[1]
seen = {}
for root, _dirs, files in os.walk(os.path.join(appdir, "usr")):
    for name in files:
        path = os.path.join(root, name)
        if os.path.islink(path) or not os.path.isfile(path):
            continue
        digest = hashlib.md5()
        with open(path, "rb") as handle:
            for chunk in iter(lambda: handle.read(1 << 20), b""):
                digest.update(chunk)
        key = digest.hexdigest()
        if key in seen:
            os.unlink(path)
            os.link(seen[key], path)
            print("    hardlink: %s -> %s"
                  % (os.path.relpath(path, appdir),
                     os.path.relpath(seen[key], appdir)))
        else:
            seen[key] = path
PY
fi

# 2c. Simbolos de depuracao nao tem uso em runtime e inchavam o binario em
# ~3,7 MB (36% do executavel).
for binpath in "$APPDIR/usr/bin/creatorcanvas" "$APPDIR/usr/bin/minipaint-standalone"; do
    if [ -f "$binpath" ]; then
        strip --strip-unneeded "$binpath" 2>/dev/null || true
    fi
done

# Qt imageformats plugins are optional, but WebP output in release packages
# must not depend on a host Qt plugin. Deploy libqwebp + its WebP runtime when
# available; otherwise the feature remains explicitly runtime-optional.
QT_PLUGIN_DIRS=()
if [[ -n "${QT_PLUGIN_PATH:-}" ]]; then
    IFS=':' read -r -a QT_PLUGIN_DIRS <<< "$QT_PLUGIN_PATH"
fi
if [[ -n "${QT_PLUGINS_DIR:-}" ]]; then
    QT_PLUGIN_DIRS+=("$QT_PLUGINS_DIR")
fi
if command -v qmake6 >/dev/null 2>&1; then
    QT_PLUGIN_DIRS+=("$(qmake6 -query QT_INSTALL_PLUGINS)")
elif command -v qmake >/dev/null 2>&1; then
    QT_PLUGIN_DIRS+=("$(qmake -query QT_INSTALL_PLUGINS)")
fi

for qt_plugins in "${QT_PLUGIN_DIRS[@]}"; do
    [[ -n "$qt_plugins" ]] || continue
    qwebp="$qt_plugins/imageformats/libqwebp.so"
    [[ -f "$qwebp" ]] || continue
    cp "$qwebp" "$APPDIR/usr/plugins/imageformats/"
    if command -v ldd >/dev/null 2>&1; then
        while IFS= read -r runtime_lib; do
            [[ -n "$runtime_lib" && -f "$runtime_lib" ]] || continue
            case "$(basename "$runtime_lib")" in
                libwebp*.so*|libsharpyuv*.so*) cp -a "$runtime_lib" "$APPDIR/usr/lib/" ;;
            esac
        done < <(ldd "$qwebp" | sed -nE 's/.*=> (\/[^ ]+).*/\1/p')
    fi
    break
done

# 3. Share assets, Models & Presets
if [ -d "$STAGING/share/creatorcanvas" ]; then
    cp -r "$STAGING/share/creatorcanvas/." "$APPDIR/usr/share/creatorcanvas/"
fi

if [ -d "$PROJECT_DIR/resources/models" ]; then
    mkdir -p "$APPDIR/usr/share/creatorcanvas/models"
    cp -r "$PROJECT_DIR/resources/models/." "$APPDIR/usr/share/creatorcanvas/models/"
fi

if [ -d "$PROJECT_DIR/resources/presets" ]; then
    mkdir -p "$APPDIR/usr/share/creatorcanvas/presets"
    cp -r "$PROJECT_DIR/resources/presets/." "$APPDIR/usr/share/creatorcanvas/presets/"
fi

# 4. Desktop entry & AppStream
install -m 0644 "$PROJECT_DIR/packaging/linux/creatorcanvas.desktop" \
        "$APPDIR/usr/share/applications/creatorcanvas.desktop"
# Metainfo must be named after the component ID or appstreamcli (invoked by
# appimagetool) refuses the package with a cid-mismatch error.
install -m 0644 "$PROJECT_DIR/packaging/linux/creatorcanvas.appdata.xml" \
        "$APPDIR/usr/share/metainfo/com.creatorcanvas.CreatorCanvas.appdata.xml"
cp "$PROJECT_DIR/packaging/linux/creatorcanvas.desktop" "$APPDIR/creatorcanvas.desktop"

# 5. Icons
install -m 0644 "$PROJECT_DIR/resources/icons/creatorcanvas.svg" \
        "$APPDIR/usr/share/icons/hicolor/scalable/apps/creatorcanvas.svg"
cp "$PROJECT_DIR/resources/icons/creatorcanvas.svg" "$APPDIR/creatorcanvas.svg"

# Raster 256x256 PNG icon
if [ ! -f "$PROJECT_DIR/packaging/linux/creatorcanvas.png" ]; then
    convert -size 256x256 xc:'#2f6fed' \
        -fill white -gravity center -pointsize 40 -annotate 0 'CC' \
        "$PROJECT_DIR/packaging/linux/creatorcanvas.png" 2>/dev/null \
    || python3 - << 'PY'
import struct, zlib
def chunk(t, d):
    c = t + d
    return struct.pack('>I', len(d)) + c + struct.pack('>I', zlib.crc32(c))
w = h = 256
raw = b''.join(b'\x00' + b'\x2f\x6f\xed' * w for _ in range(h))
png = (b'\x89PNG\r\n\x1a\n'
       + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
       + chunk(b'IDAT', zlib.compress(raw))
       + chunk(b'IEND', b''))
open('packaging/linux/creatorcanvas.png', 'wb').write(png)
PY
fi
cp "$PROJECT_DIR/packaging/linux/creatorcanvas.png" \
   "$APPDIR/usr/share/icons/hicolor/256x256/apps/creatorcanvas.png"
cp "$PROJECT_DIR/packaging/linux/creatorcanvas.png" "$APPDIR/creatorcanvas.png"
cp "$PROJECT_DIR/packaging/linux/creatorcanvas.png" "$APPDIR/.DirIcon"

# 6. Deploy Qt6 libraries and plugins
echo "==> Deploying Qt6 libraries and plugins into AppDir..."
mkdir -p "$APPDIR/usr/lib"
mkdir -p "$APPDIR/usr/plugins/platforms"
mkdir -p "$APPDIR/usr/plugins/imageformats"
mkdir -p "$APPDIR/usr/plugins/iconengines"
mkdir -p "$APPDIR/usr/plugins/platformthemes"
mkdir -p "$APPDIR/usr/plugins/xcbglintegrations"

QMAKE_BIN=""
for cmd in qmake6 qmake qtpaths6; do
    if command -v "$cmd" >/dev/null 2>&1; then
        QMAKE_BIN="$cmd"
        break
    fi
done

QT_LIBS=""
QT_PLUGINS=""
if [ -n "$QMAKE_BIN" ]; then
    if [ "$QMAKE_BIN" = "qtpaths6" ]; then
        QT_LIBS="$($QMAKE_BIN --variable QT_INSTALL_LIBS 2>/dev/null || true)"
        QT_PLUGINS="$($QMAKE_BIN --variable QT_INSTALL_PLUGINS 2>/dev/null || true)"
    else
        QT_LIBS="$($QMAKE_BIN -query QT_INSTALL_LIBS 2>/dev/null || true)"
        QT_PLUGINS="$($QMAKE_BIN -query QT_INSTALL_PLUGINS 2>/dev/null || true)"
    fi
fi

if [ -z "$QT_LIBS" ] || [ ! -d "$QT_LIBS" ]; then
    for candidate in /usr/lib/x86_64-linux-gnu /usr/lib64 /usr/lib; do
        if [ -f "$candidate/libQt6Core.so.6" ]; then
            QT_LIBS="$candidate"
            break
        fi
    done
fi

if [ -z "$QT_PLUGINS" ] || [ ! -d "$QT_PLUGINS" ]; then
    for candidate in /usr/lib/x86_64-linux-gnu/qt6/plugins /usr/lib64/qt6/plugins /usr/lib/qt6/plugins; do
        if [ -d "$candidate/platforms" ]; then
            QT_PLUGINS="$candidate"
            break
        fi
    done
fi

if [ -n "$QT_LIBS" ] && [ -d "$QT_LIBS" ]; then
    echo "    Copying Qt6 shared libraries from $QT_LIBS..."
    for lib in libQt6Core libQt6Gui libQt6Widgets libQt6DBus libQt6XcbQpa libQt6Svg libQt6OpenGL libQt6OpenGLWidgets; do
        cp -d "$QT_LIBS"/$lib.so* "$APPDIR/usr/lib/" 2>/dev/null || true
    done
    for lib in libicui18n libicuuc libicudata; do
        cp -d "$QT_LIBS"/$lib.so* "$APPDIR/usr/lib/" 2>/dev/null || true
    done
fi

if [ -n "$QT_PLUGINS" ] && [ -d "$QT_PLUGINS" ]; then
    echo "    Copying Qt6 plugins from $QT_PLUGINS..."
    for plugindir in platforms imageformats iconengines platformthemes xcbglintegrations; do
        if [ -d "$QT_PLUGINS/$plugindir" ]; then
            mkdir -p "$APPDIR/usr/plugins/$plugindir"
            cp -d -r "$QT_PLUGINS/$plugindir/." "$APPDIR/usr/plugins/$plugindir/" 2>/dev/null || true
        fi
    done
fi

# 7. AppRun entrypoint
install -m 0755 "$PROJECT_DIR/packaging/linux/AppRun.sh" "$APPDIR/AppRun"

echo "==> AppDir successfully staged at: $APPDIR"

# 8. Package AppImage if tools are available
# Extract the project version from the project() block, NOT from
# cmake_minimum_required(VERSION 3.24) (a naive grep picked 3.24 once).
VERSION=$(awk '/project\(/{flag=1} flag{print} /\)/{if(flag) exit}' "$PROJECT_DIR/CMakeLists.txt" \
    | grep -m1 -oP 'VERSION\s+\K[0-9.]+' || true)
VERSION="${VERSION:-0.1.0}"
OUTPUT_APPIMAGE="$BUILD_DIR/CreatorCanvas-${VERSION}-x86_64.AppImage"

# AppImage tools may themselves be AppImages. Extract-and-run avoids a hard
# FUSE dependency in containers/CI. Never leave an older artifact in place:
# a failed deploy must not be mistaken for a successful new package.
export APPIMAGE_EXTRACT_AND_RUN="${APPIMAGE_EXTRACT_AND_RUN:-1}"
rm -f "$OUTPUT_APPIMAGE"

if command -v linuxdeploy >/dev/null 2>&1; then
    echo "==> Running linuxdeploy..."
    LINUXDEPLOY_ARGS=(--appdir "$APPDIR" -d "$APPDIR/creatorcanvas.desktop" -i "$APPDIR/creatorcanvas.svg")
    if command -v linuxdeploy-plugin-qt >/dev/null 2>&1; then
        LINUXDEPLOY_ARGS+=(--plugin qt)
    fi
    if command -v appimagetool >/dev/null 2>&1; then
        LINUXDEPLOY_ARGS+=(--output appimage)
    fi
    linuxdeploy "${LINUXDEPLOY_ARGS[@]}" || \
        echo ">> linuxdeploy failed; trying appimagetool directly" >&2
    if [ -f "$PROJECT_DIR/CreatorCanvas-${VERSION}-x86_64.AppImage" ]; then
        mv "$PROJECT_DIR/CreatorCanvas-${VERSION}-x86_64.AppImage" "$OUTPUT_APPIMAGE"
        echo ">> AppImage created: $OUTPUT_APPIMAGE"
    fi
fi

if [ ! -f "$OUTPUT_APPIMAGE" ] && command -v appimagetool >/dev/null 2>&1; then
    appimagetool "$APPDIR" "$OUTPUT_APPIMAGE"
    echo ">> AppImage created: $OUTPUT_APPIMAGE"
elif [ ! -f "$OUTPUT_APPIMAGE" ] && command -v linuxdeployqt >/dev/null 2>&1; then
    linuxdeployqt "$APPDIR/creatorcanvas.desktop" -appimage
    echo ">> AppImage created with linuxdeployqt."
fi

if [ ! -f "$OUTPUT_APPIMAGE" ]; then
    echo ">> Erro: AppImage não foi criado; nenhum artefacto antigo foi mantido." >&2
    echo "   AppDir permanece em '$APPDIR' para diagnóstico." >&2
    exit 1
fi
