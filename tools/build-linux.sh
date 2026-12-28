#!/usr/bin/env bash
# Bazzite: build in a writable cache with the locally installed Freedesktop SDK.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
cache=${UTDC_BUILD_DIR:-"$HOME/.cache/utdc-build"}
mkdir -p "$cache/src/.local/disc-files"
cache=$(cd "$cache" && pwd -P)
cd "$root"
rsync -a --checksum README.md LICENSE CMakeLists.txt game tests tools packaging recomplauncher.json "$cache/src/"
rsync -a --exclude=.git .local/dreamcomp "$cache/src/.local/"
cp -p .local/disc-files/UTDC.BIN "$cache/src/.local/disc-files/"
cd "$cache"
flatpak run --filesystem="$cache" --command=sh org.freedesktop.Sdk//25.08 -ec '
  cmake -G Ninja -S src -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
  cmake --build build --target utdc_boot utdc_selector_test utdc_rumble_test utdc_typography_test utdc_bindings_test utdc_cdda_test utdc_practice_test utdc_memory_test utdc_interpreter_test utdc_crash_test utdc_controls_test utdc_viewport_test utdc_timing_test -j "$1"
  ctest --test-dir build --output-on-failure
' sh "${UTDC_JOBS:-8}"
printf 'Linux executable: %s/build/utdc_boot\n' "$cache"
