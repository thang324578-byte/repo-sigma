#!/usr/bin/env bash
# scripts/run_host_tests.sh
# Compiles (with cached object files) and executes all present portable C++23 host unit test suites.

set -euo pipefail

CXX="${CXX:-clang++}"
OPT="${OPT:--O1}"
OUT_DIR="${TMPDIR:-/tmp}/aetherbot_tests"
OBJ_DIR="$OUT_DIR/obj"
mkdir -p "$OUT_DIR" "$OBJ_DIR"

CXXFLAGS=(-std=c++23 -Wall -Wextra -Wpedantic "$OPT" -Isrc -Itests)

compile_obj() {
    local src="$1"
    local key="${src//\//_}"
    local obj="$OBJ_DIR/${key%.cpp}.o"
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then
        "$CXX" "${CXXFLAGS[@]}" -c "$src" -o "$obj"
    fi
    echo "$obj"
}

run_suite() {
    local name="$1"
    shift
    local objs=()
    for f in "$@"; do
        objs+=("$(compile_obj "$f")")
    done
    local bin="$OUT_DIR/$name"
    local need_link=0
    [ ! -f "$bin" ] && need_link=1
    for o in "${objs[@]}"; do
        [ "$o" -nt "$bin" ] && need_link=1
    done
    if [ "$need_link" -eq 1 ]; then
        "$CXX" "${CXXFLAGS[@]}" -Wl,--threads=1 "${objs[@]}" -o "$bin"
    fi
    echo "=== Running $name ==="
    "$bin"
}

TOTAL=0

if [ -f tests/test_config_types.cpp ]; then
    run_suite test_config_types tests/test_config_types.cpp src/state/bot_config.cpp
    TOTAL=$((TOTAL + 1))
fi

if [ -f tests/test_abm_codec.cpp ]; then
    run_suite test_abm_codec tests/test_abm_codec.cpp src/formats/crc32.cpp src/formats/abm_codec.cpp
    TOTAL=$((TOTAL + 1))
fi

if [ -f tests/test_interop_codecs.cpp ]; then
    run_suite test_interop_codecs tests/test_interop_codecs.cpp src/formats/crc32.cpp src/formats/abm_codec.cpp src/formats/gdr2_codec.cpp src/formats/slc_codec.cpp src/formats/codec_registry.cpp
    TOTAL=$((TOTAL + 1))
fi

if [ -f tests/test_tps_clock.cpp ]; then
    run_suite test_tps_clock tests/test_tps_clock.cpp src/engine/tps_clock.cpp src/engine/decimation_guard.cpp
    TOTAL=$((TOTAL + 1))
fi

if [ -f tests/test_macro_engine.cpp ]; then
    run_suite test_macro_engine tests/test_macro_engine.cpp src/macro/macro_engine.cpp src/macro/backstep_buffer.cpp
    TOTAL=$((TOTAL + 1))
fi

if [ -f tests/test_tools_core.cpp ]; then
    run_suite test_tools_core tests/test_tools_core.cpp src/tools/safe_mode_state.cpp src/tools/hitbox_culler.cpp src/tools/trajectory_sim.cpp
    TOTAL=$((TOTAL + 1))
fi

if [ -f tests/test_editor_viewmodel.cpp ]; then
    run_suite test_editor_viewmodel tests/test_editor_viewmodel.cpp src/ui/editor_viewmodel.cpp
    TOTAL=$((TOTAL + 1))
fi

if [ -f tests/test_integration_flow.cpp ]; then
    run_suite test_integration_flow tests/test_integration_flow.cpp \
        src/state/bot_config.cpp \
        src/formats/crc32.cpp src/formats/abm_codec.cpp src/formats/gdr2_codec.cpp src/formats/slc_codec.cpp src/formats/codec_registry.cpp \
        src/engine/tps_clock.cpp src/engine/decimation_guard.cpp \
        src/macro/macro_engine.cpp src/macro/backstep_buffer.cpp \
        src/tools/safe_mode_state.cpp src/ui/editor_viewmodel.cpp
    TOTAL=$((TOTAL + 1))
fi

echo "ALL HOST SUITES PASSED ($TOTAL suites)"
