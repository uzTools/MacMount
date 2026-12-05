# MMTime: how long a compressed image's chunks take to decode on the
# machine it runs on.  A boot shell, like MMProbe; probe.py --app runs it.
#
#   mkdir -p build/mmtime && cd build/mmtime
#   cmake ../../tools/vmac/mmtime -DCMAKE_TOOLCHAIN_FILE=$RETRO68/m68k-apple-macos/cmake/retro68.toolchain.cmake
#   make                       # add -DCMAKE_C_FLAGS=-DFAST for the fast ADC
#   python3 tools/vmac/probe.py --app build/mmtime/MMTime.bin --mem 4M \
#       --speed 1x --seconds 1800 --shots 6 --unwrap --image IMAGE
cmake_minimum_required(VERSION 3.12)
project(mmtime C ASM)
set(CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
file(GLOB CORE_SRC CONFIGURE_DEPENDS ${CORE_DIR}/src/*.c ${CORE_DIR}/src/*.S)
include_directories(${CORE_DIR}/include ${CORE_DIR}/src)
add_application(MMTime mmtime.c ${CORE_SRC})
# -Os, as the panel's modules are built: the time is the shipping code's.
set_target_properties(MMTime PROPERTIES COMPILE_OPTIONS "-std=c99;-Os;-Wall;-Wno-array-bounds")
