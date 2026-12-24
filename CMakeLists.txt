cmake_minimum_required(VERSION 3.16)
project(RotorReborn VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(RCSC_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(RCSC_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
find_package(OpenGL REQUIRED)
find_package(Threads REQUIRED)

set(RCSC_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)

# ---------------------------------------------------------------------------
# rcsc_core: platform independent code (asset formats, physics, game rules).
# Linked by the game, the extractor and the unit tests.
# ---------------------------------------------------------------------------
add_library(rcsc_core STATIC
  src/core/log.cpp
  src/core/math.cpp
  src/core/paths.cpp
  src/core/ini_file.cpp
  src/assets/byte_reader.cpp
  src/assets/disc_image.cpp
  src/assets/data_catalog.cpp
  src/assets/extractor.cpp
  src/assets/wad_file.cpp
  src/assets/texture.cpp
  src/assets/model.cpp
  src/assets/level_data.cpp
  src/assets/game_data.cpp
  src/assets/psx_audio.cpp
  src/assets/replay.cpp
  src/core/settings.cpp
  src/physics/heli_physics.cpp
  src/physics/collision.cpp
  src/input/input_bindings.cpp
  src/game/mission.cpp
  src/game/level_catalog.cpp
  src/game/progress.cpp
  src/game/camera.cpp
  src/game/world.cpp
  src/game/object_visuals.cpp
  src/game/effects.cpp
)
target_include_directories(rcsc_core PUBLIC src)
# The core library must not depend on SDL/OpenGL; the renderer header pulls
# in GL types only for the game executable.
target_compile_options(rcsc_core PRIVATE ${RCSC_WARNINGS})

# ---------------------------------------------------------------------------
# The game executable (SDL2 + OpenGL 3.3).
# ---------------------------------------------------------------------------
add_executable(rotorreborn
  src/main.cpp
  src/core/app.cpp
  src/rendering/gl.cpp
  src/rendering/shader.cpp
  src/rendering/texture_cache.cpp
  src/rendering/mesh_cache.cpp
  src/rendering/renderer.cpp
  src/rendering/hud_renderer.cpp
  src/audio/audio_system.cpp
  src/audio/session_audio.cpp
  src/audio/ui_audio.cpp
  src/input/input_system.cpp
  src/game/game_session.cpp
  src/ui/menu.cpp
  src/ui/screens.cpp
  src/ui/controls_menu.cpp
)
target_compile_definitions(rotorreborn PRIVATE GL_GLEXT_PROTOTYPES)
target_compile_options(rotorreborn PRIVATE ${RCSC_WARNINGS})
target_link_libraries(rotorreborn PRIVATE rcsc_core PkgConfig::SDL2 OpenGL::GL Threads::Threads)

# ---------------------------------------------------------------------------
# Stand-alone extractor: copies the game data out of the user's own disc image.
# ---------------------------------------------------------------------------
add_executable(rotorreborn-extract tools/rcsc_extract.cpp)
target_compile_options(rotorreborn-extract PRIVATE ${RCSC_WARNINGS})
target_link_libraries(rotorreborn-extract PRIVATE rcsc_core)

# Developer tool: dumps WAD contents (records, variables, models) as text.
add_executable(rotorreborn-wadinfo tools/rcsc_wadinfo.cpp)
target_compile_options(rotorreborn-wadinfo PRIVATE ${RCSC_WARNINGS})
target_link_libraries(rotorreborn-wadinfo PRIVATE rcsc_core)

# ---------------------------------------------------------------------------
# Tests (self-contained mini framework, no external dependency).
# ---------------------------------------------------------------------------
enable_testing()
add_executable(rcsc_tests
  tests/test_main.cpp
  tests/test_math.cpp
  tests/test_formats.cpp
  tests/test_physics.cpp
  tests/test_input.cpp
  tests/test_collision.cpp
  tests/test_gamedata.cpp
  tests/test_audio_visuals.cpp
  tests/test_replay.cpp
)
target_compile_options(rcsc_tests PRIVATE ${RCSC_WARNINGS})
target_link_libraries(rcsc_tests PRIVATE rcsc_core)
add_test(NAME unit_tests COMMAND rcsc_tests)

# ---------------------------------------------------------------------------
# Installation: cmake --install build --prefix ~/.local
# ---------------------------------------------------------------------------
include(GNUInstallDirs)
install(TARGETS rotorreborn rotorreborn-extract RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/rotorreborn.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES README.md LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR})
