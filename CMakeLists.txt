# pico-heroes3 - Heroes of Might and Magic III on RP2350 boards
# SPDX-License-Identifier: GPL-2.0-or-later
#
# ./build.sh BOARD   (MURR_SDK may point at another murr-sdk)
cmake_minimum_required(VERSION 3.19)

set(FRANK_BOARD "DV" CACHE STRING "Board: DV M1 M2 Z0 OL")
if(NOT MURR_SDK)
    set(MURR_SDK ${CMAKE_CURRENT_LIST_DIR}/murr-sdk)
endif()
include(${MURR_SDK}/cmake/board.cmake)
include(${FRANK_SDK_DIR}/pico_sdk_import.cmake)

project(pico_heroes3 C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

# The boards' own clocks (504 MHz), for figures to compare with pico-heroes2's;
# ./build.sh -slow is what pico-heroes2 starts at: 252 MHz, the flash and the PSRAM at 63.
if(H3_SLOW)
    set(FRANK_CPU_MHZ 252)
    set(FRANK_VREG VREG_VOLTAGE_1_30)
    set(FRANK_FLASH_MHZ 63)
    set(FRANK_PSRAM_MHZ 63)
elseif(FRANK_BOARD STREQUAL "DV")
    set(FRANK_FLASH_MHZ 126)
    set(FRANK_FLASH_RXDELAY 5)
endif()
add_subdirectory(${FRANK_SDK_DIR} murr-sdk)

file(READ ${CMAKE_CURRENT_LIST_DIR}/version.txt FW_VERSION)
string(STRIP "${FW_VERSION}" FW_VERSION)

set(ZLIB_DIR ${CMAKE_CURRENT_LIST_DIR}/third_party/zlib)
add_library(h3zlib STATIC EXCLUDE_FROM_ALL ${ZLIB_DIR}/adler32.c ${ZLIB_DIR}/crc32.c ${ZLIB_DIR}/inffast.c
    ${ZLIB_DIR}/inflate.c ${ZLIB_DIR}/inftrees.c ${ZLIB_DIR}/zutil.c)
target_include_directories(h3zlib PUBLIC ${ZLIB_DIR})
target_compile_options(h3zlib PRIVATE -O2 -w -fno-short-enums)

# ---- the test firmware ----
file(GLOB H3_CORE CONFIGURE_DEPENDS src/core/*.cpp)
add_executable(test src/test/main.cpp src/test/platform.cpp src/test/screen.cpp src/test/receive.cpp ${H3_CORE})
target_compile_definitions(test PRIVATE FW_NAME="heroes3-test" FW_VERSION="${FW_VERSION}" FW_BOARD="${FRANK_BOARD}"
    H3_FAST=__not_in_flash_func "H3_COLD=__attribute__((section(\".psram_bss\")))" FRANK_CORE1_STACK=4096)
if(FRANK_BOARD STREQUAL "Z0")   # its USB host over PIO takes more SRAM
    target_compile_definitions(test PRIVATE H3_BAND_H=10)
endif()
target_compile_options(test PRIVATE -O2 $<$<COMPILE_LANGUAGE:CXX>:-include pico.h>)
target_link_libraries(test h3zlib frank_video frank_storage frank_input)
target_link_options(test PRIVATE LINKER:--defsym=__dso_handle=0)   # murr-sdk's linker script lacks it
frank_firmware(test NAME heroes3-test)
