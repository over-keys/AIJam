#!/usr/bin/env bash
# JUCE 8.0.12, Linux with X11. Use a temporary settings directory for presets.
set -euo pipefail
modules=$(cd "${1:?Pass the JUCE source directory}/modules" && pwd)
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
flags=(-I"$modules" -I/usr/include/freetype2 -pthread -fPIC -O0 -g0
       -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_WEB_BROWSER=0
       -DJUCE_USE_CURL=0 -DJUCE_USE_XSHM=0 -DJUCE_MODAL_LOOPS_PERMITTED=1
       -DNDEBUG -DJUCE_VST3_CAN_REPLACE_VST2=0 -DAIJAM_VERSION_STRING='"test"')
for m in gui_basics graphics graphics_Harfbuzz core core_CompilationTime events \
         audio_basics audio_processors audio_processors_headless data_structures gui_extra audio_formats audio_devices audio_utils; do
    dir=$m
    case "$m" in graphics_Harfbuzz) dir=graphics;; core_CompilationTime) dir=core;; esac
    "${CXX:-g++}" -std=c++17 "${flags[@]}" -c "$modules/juce_$dir/juce_$m.cpp" -o "$tmp/$m.o"
done
"${CC:-gcc}" "${flags[@]}" -c "$modules/juce_graphics/juce_graphics_Sheenbidi.c" -o "$tmp/bidi.o"
for target in editor standalone; do
    "${CXX:-g++}" -std=c++17 "${flags[@]}" -Itests/mock "tests/ui/${target}_smoke.cpp" "$tmp"/*.o \
        -ldl -lrt -lz -lfontconfig -lfreetype -lX11 -lasound -o "$tmp/$target"
done
export XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}"
export HOME="$tmp" XDG_CONFIG_HOME="$tmp/.config" AIJAM_TEST_HOME="$tmp"
mkdir -p "$XDG_CONFIG_HOME"
"$tmp/editor"
"$tmp/standalone"
