#!/usr/bin/env bash
# Build build/HippoMan-x86_64.AppImage from a native build.
#
#   packaging/appimage.sh BINARY OUTDIR
#
# Bundles libSDL2 (and nothing else: glibc, X11/Wayland, audio and GL come from
# the user's system, as AppImages expect).  Build on the oldest distro you want
# to support -- the AppImage runs on that glibc and anything newer; the release
# workflow builds on Ubuntu 22.04.
#
# Needs appimagetool on PATH, or set APPIMAGETOOL=/path/to/appimagetool.AppImage
# (https://github.com/AppImage/appimagetool/releases).
set -euo pipefail
BIN=$1; OUTDIR=$2
HERE=$(cd "$(dirname "$0")" && pwd)
ARCH=${ARCH:-$(uname -m)}
APPDIR=$OUTDIR/AppDir
TOOL=${APPIMAGETOOL:-appimagetool}

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib" "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"
cp "$BIN" "$APPDIR/usr/bin/hippoman"
strip "$APPDIR/usr/bin/hippoman" 2>/dev/null || true

# libSDL2 as the binary resolves it here.
sdl=$(ldd "$BIN" | awk '/libSDL2-2\.0\.so/ {print $3; exit}')
[ -n "$sdl" ] || { echo "appimage.sh: $BIN does not link libSDL2"; exit 1; }
cp -L "$sdl" "$APPDIR/usr/lib/"

cp "$HERE/hippoman.desktop" "$APPDIR/usr/share/applications/"
cp "$HERE/hippoman.desktop" "$APPDIR/"
cp "$HERE/hippoman.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/"
cp "$HERE/hippoman.png" "$APPDIR/hippoman.png"
ln -sf hippoman.png "$APPDIR/.DirIcon"
cat > "$APPDIR/AppRun" <<'RUN'
#!/bin/sh
HERE=$(dirname "$(readlink -f "$0")")
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$HERE/usr/bin/hippoman" "$@"
RUN
chmod +x "$APPDIR/AppRun"

APPIMAGE_EXTRACT_AND_RUN=1 ARCH=$ARCH "$TOOL" --no-appstream "$APPDIR" "$OUTDIR/HippoMan-$ARCH.AppImage"
echo "Built $OUTDIR/HippoMan-$ARCH.AppImage"
