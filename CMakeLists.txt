# pico-heroes - Heroes of Might and Magic I, II, III and IV on RP2350 boards
# SPDX-License-Identifier: GPL-2.0-or-later
#
# ./build.sh BOARD   (MURR_SDK may point at another murr-sdk)
cmake_minimum_required(VERSION 3.19)

set(PORT_VERSION "0.0.2")   # the firmware's version; HoMM2's own is in src/heroes2/CMakeLists.txt

set(FRANK_BOARD "DV" CACHE STRING "Board: DV M1 M2 Z0 OL")
if(NOT MURR_SDK)
    set(MURR_SDK ${CMAKE_CURRENT_LIST_DIR}/murr-sdk)
endif()
include(${MURR_SDK}/cmake/board.cmake)
include(${FRANK_SDK_DIR}/pico_sdk_import.cmake)

project(pico_heroes C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(PICO_CXX_ENABLE_EXCEPTIONS 1)   # HoMM2's engine throws and uses dynamic_cast
set(PICO_CXX_ENABLE_RTTI 1)
pico_sdk_init()

# A socket takes modules with 4 MB of flash and with 16: what there is is asked of the chip at the start
# (h2flashSize()). The board file's 4 MB of M1 would make the SDK stop at a write beyond them.
add_compile_definitions(PICO_FLASH_SIZE_BYTES=16777216)

# The clocks the board starts at: 252 MHz, 1.30 V, the flash and the PSRAM at 63; the Board
# window has the faster ones (src/heroes2/src/port/speed.cpp). ./build.sh -fast starts at the
# board's own 504 MHz, for the measurements.
if(NOT H3_FASTEST)
    set(FRANK_CPU_MHZ 252)
    set(FRANK_VREG VREG_VOLTAGE_1_30)
    set(FRANK_FLASH_MHZ 63)
    set(FRANK_PSRAM_MHZ 63)
elseif(FRANK_BOARD STREQUAL "DV")
    set(FRANK_FLASH_MHZ 126)
    set(FRANK_FLASH_RXDELAY 5)
endif()
add_subdirectory(${FRANK_SDK_DIR} murr-sdk)

set(ZLIB_DIR ${CMAKE_CURRENT_LIST_DIR}/third_party/zlib)
add_library(zlib STATIC EXCLUDE_FROM_ALL ${ZLIB_DIR}/adler32.c ${ZLIB_DIR}/compress.c ${ZLIB_DIR}/crc32.c
    ${ZLIB_DIR}/deflate.c ${ZLIB_DIR}/inffast.c ${ZLIB_DIR}/inflate.c ${ZLIB_DIR}/inftrees.c ${ZLIB_DIR}/trees.c
    ${ZLIB_DIR}/uncompr.c ${ZLIB_DIR}/zutil.c)
target_include_directories(zlib PUBLIC ${ZLIB_DIR})
target_compile_options(zlib PRIVATE -O2 -w -fno-short-enums)
get_directory_property(BOARD_NAME DIRECTORY ${FRANK_SDK_DIR} DEFINITION FRANK_BOARD_NAME)

# ---- heroes3: the start screen and HoMM3, the first image; test: the measurements ----
file(GLOB H3_CORE CONFIGURE_DEPENDS src/heroes3/core/*.cpp src/heroes3/board/*.cpp src/heroes3/two/*.cpp)
function(h3_firmware target name main)
    add_executable(${target} ${main} ${ARGN} ${H3_CORE})
    target_compile_definitions(${target} PRIVATE FW_NAME="${name}" FW_VERSION="${PORT_VERSION}" FW_BOARD="${FRANK_BOARD}" FW_BOARD_NAME="${BOARD_NAME}"
        H3_FAST=__not_in_flash_func "H3_COLD=__attribute__((section(\".psram_bss\")))" FRANK_CORE1_STACK=4096 FRANK_AUDIO_RING=1024 FRANK_AUDIO_DMA_FRAMES=128)
    if(FRANK_BOARD STREQUAL "Z0")   # its USB host over PIO takes more SRAM
        target_compile_definitions(${target} PRIVATE H3_BAND_H=10)
    endif()
    target_compile_options(${target} PRIVATE -O2 $<$<COMPILE_LANGUAGE:CXX>:-include pico.h>)
    target_link_libraries(${target} zlib frank_video frank_audio frank_storage frank_input hardware_flash)
    target_link_options(${target} PRIVATE LINKER:--defsym=__dso_handle=0)   # murr-sdk's linker script lacks it
    frank_firmware(${target} NAME ${name})
    # the next image begins there (src/heroes3/two/two.h): HoMM2's after this one, HoMM1's after HoMM4's
    if(target MATCHES "^heroes4")
        set(room 0x160000)
    elseif(target MATCHES "^heroes1")
        set(room 0xA0000)
    else()
        set(room 0x100000)
    endif()
    target_link_options(${target} PRIVATE LINKER:--defsym=__frank_flash_reserve=${room})
endfunction()
# the clocks' choice, the date and the flash's writing are the same code as HoMM2's
file(GLOB H3_APP CONFIGURE_DEPENDS src/heroes3/app/*.cpp)
h3_firmware(heroes3 heroes3 ${H3_APP} src/heroes2/src/port/flash.cpp src/heroes2/src/port/speed.cpp src/heroes2/src/port/clock.cpp src/heroes2/src/port/shared.cpp)
target_include_directories(heroes3 PRIVATE src/heroes2/src/port)
h3_firmware(test heroes3-test src/heroes3/test/main.cpp)

# ---- heroes4: Heroes IV so far, a map and the towns ----
file(GLOB H4_APP CONFIGURE_DEPENDS src/heroes4/core/*.cpp src/heroes4/app/*.cpp)
set(H4_PORT src/heroes3/app/input.cpp src/heroes3/two/two.cpp src/heroes2/src/port/flash.cpp src/heroes2/src/port/speed.cpp src/heroes2/src/port/clock.cpp src/heroes2/src/port/shared.cpp)
# heroes4 starts by itself, for work on it; heroes4_image is the third image, behind HoMM2's
foreach(t heroes4 heroes4_image)
    h3_firmware(${t} ${t} ${H4_APP} ${H4_PORT})
    target_include_directories(${t} PRIVATE src/heroes2/src/port)
    target_compile_definitions(${t} PRIVATE H3_FILES=13)   # eight archives, the pictures and those of battles, a map or a film, the films' colours, one to spare
endforeach()
target_link_options(heroes4_image BEFORE PRIVATE "LINKER:-L${CMAKE_CURRENT_LIST_DIR}/src/heroes4/ld")
pico_add_link_depend(heroes4_image ${CMAKE_CURRENT_LIST_DIR}/src/heroes4/ld/pico_flash_region.ld)

# ---- heroes1: Heroes I so far, its maps in the game's screen; heroes1_image is the fourth image ----
file(GLOB H1_APP CONFIGURE_DEPENDS src/heroes1/core/*.cpp src/heroes1/app/*.cpp)
foreach(t heroes1 heroes1_image)
    h3_firmware(${t} ${t} ${H1_APP} ${H4_PORT})
    target_include_directories(${t} PRIVATE src/heroes2/src/port)
endforeach()
target_link_options(heroes1_image BEFORE PRIVATE "LINKER:-L${CMAKE_CURRENT_LIST_DIR}/src/heroes1/ld")
pico_add_link_depend(heroes1_image ${CMAKE_CURRENT_LIST_DIR}/src/heroes1/ld/pico_flash_region.ld)

# ---- HoMM2, the second image; the four in one file, and one without HoMM4 and HoMM1 for a flash of 4 MB ----
add_subdirectory(src/heroes2 heroes2)
string(TOLOWER "${FRANK_BOARD}" BL)
# the firmware's file is named as in the sister projects: m1p2 m2p2 DVp2 PCp2 z0p2
set(TAG_DV DVp2)
set(TAG_OL PCp2)
set(TAG ${TAG_${FRANK_BOARD}})
if(NOT TAG)
    set(TAG ${BL}p2)
endif()
set(BOTH ${CMAKE_BINARY_DIR}/${TAG}-pico-heroes.uf2)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(OUTPUT ${BOTH}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/tools/uf2join.py ${BOTH}
        ${CMAKE_BINARY_DIR}/${BL}_heroes3.uf2 ${CMAKE_BINARY_DIR}/heroes2/${BL}_heroes2.uf2 ${CMAKE_BINARY_DIR}/${BL}_heroes4_image.uf2 ${CMAKE_BINARY_DIR}/${BL}_heroes1_image.uf2
    DEPENDS heroes3 heroes2 heroes4_image heroes1_image tools/uf2join.py VERBATIM)
set(SMALL ${CMAKE_BINARY_DIR}/${TAG}-pico-heroes-4mb.uf2)
add_custom_command(OUTPUT ${SMALL}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/tools/uf2join.py ${SMALL}
        ${CMAKE_BINARY_DIR}/${BL}_heroes3.uf2 ${CMAKE_BINARY_DIR}/heroes2/${BL}_heroes2.uf2
    DEPENDS heroes3 heroes2 tools/uf2join.py VERBATIM)
set(BOTH_ELF ${CMAKE_BINARY_DIR}/${BL}_heroes.elf)   # for the debugger, with HoMM3's symbols
add_custom_command(OUTPUT ${BOTH_ELF}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/tools/elfjoin.py ${BOTH_ELF} $<TARGET_FILE:heroes3> $<TARGET_FILE:heroes2> $<TARGET_FILE:heroes4_image> $<TARGET_FILE:heroes1_image>
    DEPENDS heroes3 heroes2 heroes4_image heroes1_image tools/elfjoin.py VERBATIM)
add_custom_target(heroes ALL DEPENDS ${BOTH} ${SMALL} ${BOTH_ELF})
