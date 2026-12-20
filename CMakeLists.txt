# CMakeLists.txt
# CMake / Geode v6 / C++23 / Android64 & Android32 / GD 2.209

cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(AetherBot VERSION 1.0.0 LANGUAGES CXX)

set(AETHER_CORE_SOURCES
    src/state/bot_config.cpp
    src/formats/crc32.cpp
    src/formats/abm_codec.cpp
    src/formats/gdr2_codec.cpp
    src/formats/slc_codec.cpp
    src/formats/codec_registry.cpp
    src/engine/tps_clock.cpp
    src/engine/decimation_guard.cpp
    src/macro/macro_engine.cpp
    src/macro/backstep_buffer.cpp
    src/tools/safe_mode_state.cpp
    src/tools/hitbox_culler.cpp
    src/tools/trajectory_sim.cpp
    src/ui/editor_viewmodel.cpp
)

set(AETHER_GEODE_SOURCES
    src/main.cpp
    src/state/bot_runtime.cpp
    src/hooks/speedhack_audio.cpp
    src/hooks/game_layer_hooks.cpp
    src/hooks/play_layer_hooks.cpp
    src/hooks/visual_overlays.cpp
    src/ui/glass_theme.cpp
    src/ui/touch_blocker.cpp
    src/ui/floating_pill.cpp
    src/ui/quick_dock.cpp
    src/ui/control_hub.cpp
    src/ui/macro_editor_drawer.cpp
    src/ui/pause_clean_exit.cpp
)

add_library(${PROJECT_NAME} SHARED
    ${AETHER_CORE_SOURCES}
    ${AETHER_GEODE_SOURCES}
)

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please define GEODE_SDK environment variable.")
else()
    message(STATUS "Found Geode SDK: $ENV{GEODE_SDK}")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})
