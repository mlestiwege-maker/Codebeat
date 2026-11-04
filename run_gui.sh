#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$ROOT_DIR/build_gui"

if [[ -f "$ROOT_DIR/.env" ]]; then
	set -a
	source "$ROOT_DIR/.env"
	set +a
fi
cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DCODEBEAT_BUILD_GUI=ON
cmake --build "$BUILD_DIR" -j

is_background=0
for arg in "$@"; do
	if [[ "$arg" == "--background" || "$arg" == "--tray" || "$arg" == "--hidden" ]]; then
		is_background=1
		break
	fi
done

if [[ "$is_background" -eq 1 ]]; then
	listener_bin="$BUILD_DIR/codebeat_standby_listener"
	if [[ -x "$listener_bin" ]]; then
		if ! pgrep -f "${listener_bin}" >/dev/null 2>&1; then
			"$listener_bin" >/tmp/codebeat_standby_listener.log 2>&1 &
		fi
	fi
	export CODEBEAT_EXTERNAL_STANDBY=1
fi

exec "$BUILD_DIR/codebeat_gui" "$@"
