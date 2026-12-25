# HoMM2 (fheroes2) as the second image of the firmware: see ../heroes3/two/two.h
# SPDX-License-Identifier: GPL-2.0-or-later

set(PORT_VERSION "0.0.1")   # HoMM2's version
set(H2 ${CMAKE_CURRENT_LIST_DIR}/fheroes2/src)

file(GLOB_RECURSE H2_SOURCES CONFIGURE_DEPENDS ${H2}/engine/*.cpp ${H2}/fheroes2/*.cpp ${H2}/thirdparty/*.c)
list(FILTER H2_SOURCES EXCLUDE REGEX "/(driver|smk2avi)\\.c$|/engine/audio\\.cpp$")   # audio.cpp: SDL_mixer, the port brings its own
file(GLOB_RECURSE H2_HEADERS CONFIGURE_DEPENDS ${H2}/fheroes2/*.h)
set(H2_INCLUDES "")
foreach(h ${H2_HEADERS})
    get_filename_component(d ${h} DIRECTORY)
    list(APPEND H2_INCLUDES ${d})
endforeach()
list(REMOVE_DUPLICATES H2_INCLUDES)
# The PC's SDL2 headers stand in for the declarations; only these of them: the rest of
# /usr/include would get in glibc's
find_path(H2_SDL2 SDL2/SDL_stdinc.h PATHS /usr/include NO_CMAKE_FIND_ROOT_PATH)
find_path(H2_SDL2_REAL SDL2/_real_SDL_config.h PATHS /usr/include/x86_64-linux-gnu NO_CMAKE_FIND_ROOT_PATH)
find_path(H2_ZLIB zlib.h PATHS /usr/include NO_CMAKE_FIND_ROOT_PATH)
if(H2_SDL2 AND H2_ZLIB)
    file(COPY ${H2_SDL2}/SDL2 ${H2_ZLIB}/zlib.h ${H2_ZLIB}/zconf.h DESTINATION ${CMAKE_BINARY_DIR}/hostinc)
    if(H2_SDL2_REAL)
        file(COPY ${H2_SDL2_REAL}/SDL2/_real_SDL_config.h DESTINATION ${CMAKE_BINARY_DIR}/hostinc/SDL2)
    endif()
endif()

add_library(engine STATIC EXCLUDE_FROM_ALL ${H2_SOURCES})
target_include_directories(engine PRIVATE ${ZLIB_DIR} src/port src/port/newlib ${H2}/engine ${H2}/thirdparty/libsmacker ${H2_INCLUDES})
target_compile_definitions(engine PRIVATE H2_NO_THREADS=1 PICO_ON_DEVICE=1)
target_compile_options(engine PRIVATE -mcpu=cortex-m33 -mthumb -march=armv8-m.main+fp+dsp -mfloat-abi=softfp
    -Os -ffunction-sections -fdata-sections -fno-short-enums -w
    "SHELL:-idirafter ${CMAKE_BINARY_DIR}/hostinc/SDL2" "SHELL:-idirafter ${CMAKE_BINARY_DIR}/hostinc")
# int32_t is long here and SDL takes int *; this file goes away with the port's own display
set_source_files_properties(${H2}/engine/screen.cpp PROPERTIES COMPILE_OPTIONS "-fpermissive;-O2")
# what draws the picture is built for speed, the rest for size (the XIP cache is 16 KB)
set_source_files_properties(${H2}/engine/image.cpp ${H2}/thirdparty/libsmacker/smacker.c
    ${H2}/fheroes2/gui/interface_gamearea.cpp ${H2}/fheroes2/maps/maps_tiles_render.cpp ${H2}/fheroes2/maps/maps_tiles.cpp
    PROPERTIES COMPILE_OPTIONS -O2)
# libsmacker's buffers come from the engine's heap (src/port/heap.cpp), not malloc's
set_source_files_properties(${H2}/thirdparty/libsmacker/smacker.c PROPERTIES
    COMPILE_DEFINITIONS "malloc=h2_c_malloc;calloc=h2_c_calloc;free=h2_c_free")
# the engine's main() is called by the port's, after the board is up
set_source_files_properties(${H2}/fheroes2/game/fheroes2.cpp PROPERTIES COMPILE_DEFINITIONS main=fheroes2_main)

file(GLOB H2_PORT CONFIGURE_DEPENDS src/port/*.cpp)
add_executable(heroes2 ${H2_PORT} ../heroes3/two/two.cpp)
target_include_directories(heroes2 PRIVATE src/port src/port/newlib ../heroes3/two ${H2}/engine ${H2_INCLUDES}
    ${CMAKE_BINARY_DIR}/hostinc/SDL2 ${CMAKE_BINARY_DIR}/hostinc)
target_compile_definitions(heroes2 PRIVATE FW_BOARD_NAME="${BOARD_NAME}" FW_NAME="heroes2" FW_VERSION="${PORT_VERSION}" FW_BOARD="${FRANK_BOARD}"
    H2_NO_THREADS=1 PICO_ON_DEVICE=1
    FRANK_CORE1_STACK=4096     # core 1 scans the picture out and mixes the sound: 0.8 KB used
    FRANK_AUDIO_RING=1024 FRANK_AUDIO_DMA_FRAMES=128)   # 46 ms at 22050 Hz, 5 KB of SRAM
target_compile_options(heroes2 PRIVATE -fno-short-enums)   # as the engine: they share enums
target_link_libraries(heroes2 engine zlib frank_video frank_storage frank_input frank_audio hardware_flash)
target_link_options(heroes2 PRIVATE LINKER:--defsym=__dso_handle=0)
# The engine runs on one core: one copy of each thread_local, libgcc's emutls (malloc on first
# use). The SDK's per-core emutls wants __emutls_array_start/end, which murr-sdk's
# ld/memmap_frank.ld does not provide: every thread_local was at address 0 (hw-confirmed 2026-12-22, DV)
pico_set_thread_local_implementation(heroes2 global)
frank_firmware(heroes2 NAME heroes2)
# its place in the flash, before the SDK's own file of that name
target_link_options(heroes2 BEFORE PRIVATE "LINKER:-L${CMAKE_CURRENT_LIST_DIR}/ld")
pico_add_link_depend(heroes2 ${CMAKE_CURRENT_LIST_DIR}/ld/pico_flash_region.ld)
