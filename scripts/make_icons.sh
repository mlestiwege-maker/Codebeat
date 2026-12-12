#!/usr/bin/env bash
# Generate Android launcher icons + hicolor desktop icons from the master
# artwork. Usage: scripts/make_icons.sh [source-png]
# Default source: <repo>/codebeat_icon.png (the supplied Codebeat artwork).
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SRC="${1:-$ROOT_DIR/codebeat_icon.png}"

if [ ! -f "$SRC" ]; then
    echo "Icon source not found: $SRC" >&2
    echo "Place the artwork PNG at that path, then re-run this script." >&2
    exit 1
fi

gen() { # $1 = output, $2 = size px (forced square)
    mkdir -p "$(dirname "$1")"
    if command -v magick >/dev/null 2>&1; then
        magick "$SRC" -resize "${2}x${2}!" "$1"
    elif command -v convert >/dev/null 2>&1; then
        convert "$SRC" -resize "${2}x${2}!" "$1"
    else
        ffmpeg -loglevel error -y -i "$SRC" -vf "scale=$2:$2" -frames:v 1 "$1"
    fi
}

# Android launcher densities (android/android/res/mipmap-*)
gen "$ROOT_DIR/android/android/res/mipmap-mdpi/ic_launcher.png" 48
gen "$ROOT_DIR/android/android/res/mipmap-hdpi/ic_launcher.png" 72
gen "$ROOT_DIR/android/android/res/mipmap-xhdpi/ic_launcher.png" 96
gen "$ROOT_DIR/android/android/res/mipmap-xxhdpi/ic_launcher.png" 144
gen "$ROOT_DIR/android/android/res/mipmap-xxxhdpi/ic_launcher.png" 192

# Linux hicolor theme icons (packaging/icons/hicolor/<size>x<size>/apps/)
for size in 16 24 32 48 64 128 256 512; do
    gen "$ROOT_DIR/packaging/icons/hicolor/${size}x${size}/apps/codebeat.png" "$size"
done

echo "Icons generated from $SRC"
echo "Next: rebuild the APKs (android/build-apk.sh) and run scripts/install_desktop.sh"
