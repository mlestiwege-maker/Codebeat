#!/usr/bin/env bash
# Install the Codebeat launcher entry + hicolor icons for this user:
#   ~/.local/share/applications/codebeat.desktop
#   ~/.local/share/icons/hicolor/<size>x<size>/apps/codebeat.png
# Run scripts/make_icons.sh first so the icon files exist.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APPS_DIR="$HOME/.local/share/applications"
ICONS_DIR="$HOME/.local/share/icons/hicolor"

mkdir -p "$APPS_DIR" "$ICONS_DIR"

if [ -d "$ROOT_DIR/packaging/icons/hicolor" ]; then
    cp -r "$ROOT_DIR/packaging/icons/hicolor/." "$ICONS_DIR/"
    gtk-update-icon-cache -f "$ICONS_DIR" >/dev/null 2>&1 || true
else
    echo "Note: no generated icons yet — run scripts/make_icons.sh, then re-run this."
fi

cat > "$APPS_DIR/codebeat.desktop" <<EOF
[Desktop Entry]
Type=Application
Version=1.0
Name=Codebeat
GenericName=AI Assistant
Comment=Local AI assistant (voice, chat and automation)
Exec=$ROOT_DIR/run_gui.sh
Icon=codebeat
Terminal=false
Categories=Utility;Network;
Keywords=assistant;voice;ai;chat;
StartupWMClass=codebeat_gui
EOF
chmod +x "$APPS_DIR/codebeat.desktop"

echo "Installed launcher: $APPS_DIR/codebeat.desktop"
