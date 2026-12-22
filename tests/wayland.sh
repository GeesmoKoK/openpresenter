#!/bin/bash
# The e2e suite on a real Wayland session nobody sees (threaded rendering, unlike ctest's offscreen platform).
# tests/wayland.sh [build dir] [test functions...]   needs mutter; each run has its own compositor and network
cd "$(dirname "$0")/.." || exit 1
B=${1:-build}; shift
export WAYLAND_DISPLAY=op-test-$$ QT_QPA_PLATFORM=wayland QT_FORCE_STDERR_LOGGING=1
mutter --headless --wayland --no-x11 --wayland-display=$WAYLAND_DISPLAY --virtual-monitor 1920x1080 >/dev/null 2>&1 & M=$!
trap 'kill $M' EXIT
for _ in $(seq 50); do [ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ] && break; sleep 0.1; done
timeout 200 unshare -rn bash -c 'ip link set lo up; exec "$@"' _ "$B/test_e2e" "$PWD/$B/openpresenter" "$@"
