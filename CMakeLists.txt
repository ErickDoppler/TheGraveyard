cmake_minimum_required(VERSION 3.25)
project(TheGraveyard VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# SDL3 (zlib licence), linked statically: the game is one file.
include(FetchContent)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON  CACHE BOOL "" FORCE)
foreach(sub TEST_LIBRARY TESTS EXAMPLES INSTALL UNINSTALL GPU RENDER CAMERA HAPTIC HIDAPI_LIBUSB SENSOR DIALOG POWER OPENGLES)
  set(SDL_${sub} OFF CACHE BOOL "" FORCE)
endforeach()
set(SDL_OPENGL ON CACHE BOOL "" FORCE)
set(SDL_JOYSTICK ON CACHE BOOL "" FORCE)   # flight sticks and game pads
set(SDL_HIDAPI ON CACHE BOOL "" FORCE)     # (those of the consoles are read by it)
FetchContent_Declare(SDL3
  URL      https://github.com/libsdl-org/SDL/releases/download/release-3.4.16/SDL3-3.4.16.tar.gz
  URL_HASH SHA256=7322236cd12090c3eb40b9728be4d49c76f66ad17d04369584d4ecad5cf77c68
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(SDL3)

# The sound of the biplane: a library of its own (C++17, a plain C interface), and a program that writes it into .wav files.
add_library(aerosynth STATIC src/dsp/aerosynth.cpp src/dsp/engine_synth.cpp src/spatial/rooms.cpp src/spatial/wind_acoustic_synth.cpp)
target_include_directories(aerosynth PUBLIC src)
target_compile_features(aerosynth PUBLIC cxx_std_17)
set_target_properties(aerosynth PROPERTIES CXX_STANDARD 17)
target_compile_options(aerosynth PRIVATE -O2 -Wall -Wextra)
add_executable(aerosynth_cli src/cli/main.cpp)
set_target_properties(aerosynth_cli PROPERTIES CXX_STANDARD 17)
target_compile_definitions(aerosynth_cli PRIVATE AERO_LIVE)
target_link_libraries(aerosynth_cli PRIVATE aerosynth SDL3::SDL3-static -static)

# The octopus's living flyer: its jets and the air along its skin, a library and a program in the same way.
add_library(biojet STATIC src/dsp/biojet.cpp src/dsp/biojet_synth.cpp src/spatial/rooms.cpp src/spatial/bio_slipstream_synth.cpp)
target_include_directories(biojet PUBLIC src)
target_compile_features(biojet PUBLIC cxx_std_17)
set_target_properties(biojet PROPERTIES CXX_STANDARD 17)
target_compile_options(biojet PRIVATE -O2 -Wall -Wextra)
add_executable(biojet_cli src/cli/biojet_main.cpp)
set_target_properties(biojet_cli PROPERTIES CXX_STANDARD 17)
target_compile_definitions(biojet_cli PRIVATE BIOJET_LIVE)
target_link_libraries(biojet_cli PRIVATE biojet SDL3::SDL3-static -static)
# the dragonfly's wings (docs/ORNITHOPTER-README.md)
add_library(ornithopter STATIC src/dsp/ornithopter.cpp src/dsp/ornithopter_wing_synth.cpp src/spatial/ornithopter_space_synth.cpp)
target_link_libraries(ornithopter PRIVATE biojet)
target_include_directories(ornithopter PUBLIC src)
target_compile_features(ornithopter PUBLIC cxx_std_17)
set_target_properties(ornithopter PROPERTIES CXX_STANDARD 17)
target_compile_options(ornithopter PRIVATE -O2 -Wall -Wextra)
add_executable(orni_cli src/cli/orni_main.cpp)
set_target_properties(orni_cli PROPERTIES CXX_STANDARD 17)
target_compile_definitions(orni_cli PRIVATE ORNI_LIVE)
target_link_libraries(orni_cli PRIVATE ornithopter SDL3::SDL3-static -static)

# What the game and the dedicated server have in common.
add_library(yard OBJECT
  src/net/net.cpp
  src/net/identity.cpp
  src/net/router.cpp
  src/game/match.cpp
  src/game/settings.cpp
  src/game/bots.cpp
  src/game/voices.cpp
  src/game/pilot.cpp
  src/saver/world.cpp
  src/saver/biplane.cpp
  src/saver/crafts.cpp
  src/saver/creature.cpp
  src/world/graveyard.cpp
  src/world/farland.cpp
  src/world/farsheets.cpp
  src/world/shipwrecks.cpp
  src/world/shipwrecks2.cpp
  src/world/simpler.cpp
  src/core/log.cpp
  src/core/paths.cpp
  src/core/profiler.cpp
  src/core/jobs.cpp
  src/gfx/gl.cpp)
target_include_directories(yard PUBLIC src src/saver third_party)
target_compile_definitions(yard PRIVATE MC_VERSION="${PROJECT_VERSION}" MC_PROFILER=0 MC_DEBUG_FEATURES=0 UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_compile_options(yard PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(yard PRIVATE aerosynth ornithopter biojet SDL3::SDL3)

add_executable(TheGraveyard WIN32
  src/saver/main.cpp
  src/game/ui.cpp
  src/game/game.cpp
  src/vr/vr.cpp
  src/render/textpage.cpp
  res/graveyard.rc)
target_include_directories(TheGraveyard PRIVATE src src/saver third_party)
set_source_files_properties(src/game/match.cpp PROPERTIES COMPILE_DEFINITIONS GRAVEYARD_VERSION="${PROJECT_VERSION}")
target_compile_definitions(TheGraveyard PRIVATE MC_VERSION="${PROJECT_VERSION}" MC_PROFILER=0 MC_DEBUG_FEATURES=0
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
target_compile_options(TheGraveyard PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(TheGraveyard PRIVATE yard aerosynth ornithopter biojet SDL3::SDL3 opengl32 gdi32 user32 advapi32 shell32 ws2_32 bcrypt)
target_link_options(TheGraveyard PRIVATE -static -static-libgcc -static-libstdc++ $<$<CONFIG:Release>:-s>
  -Wl,--dynamicbase -Wl,--nxcompat -Wl,--high-entropy-va -Wl,--insert-timestamp)

# The dedicated server: the same server and the same computer pilots without the game, with a window of plain Windows; it draws nothing and needs no graphics card.
add_executable(GraveyardServer WIN32 src/server/main.cpp res/server.rc)
target_compile_definitions(GraveyardServer PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_options(GraveyardServer PRIVATE -municode)
target_compile_options(GraveyardServer PRIVATE -municode -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(GraveyardServer PRIVATE yard aerosynth ornithopter biojet SDL3::SDL3 opengl32 winmm comctl32 gdi32 user32 advapi32 shell32 ws2_32 bcrypt)
target_link_options(GraveyardServer PRIVATE -static -static-libgcc -static-libstdc++ $<$<CONFIG:Release>:-s>
  -Wl,--dynamicbase -Wl,--nxcompat -Wl,--high-entropy-va -Wl,--insert-timestamp)

# The server, the wire and the rules, tried without a window.
add_executable(landtest src/world/landtest.cpp src/world/farland.cpp src/world/graveyard.cpp src/world/shipwrecks.cpp src/world/shipwrecks2.cpp src/core/jobs.cpp)
target_include_directories(landtest PRIVATE src)
target_compile_options(landtest PRIVATE -Wall -Wextra)
target_link_options(landtest PRIVATE -static)
add_executable(matchtest src/game/matchtest.cpp src/game/bots.cpp src/game/voices.cpp src/game/pilot.cpp src/game/match.cpp src/net/net.cpp src/net/identity.cpp src/saver/biplane.cpp src/saver/crafts.cpp)
target_include_directories(matchtest PRIVATE src src/saver)
target_compile_options(matchtest PRIVATE -Wall -Wextra)
target_link_libraries(matchtest PRIVATE ws2_32 bcrypt advapi32)
target_link_options(matchtest PRIVATE -static)
