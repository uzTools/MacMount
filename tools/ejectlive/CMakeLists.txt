# EjectLive: an eject Control call to every .MacMount drive whose volume
# is ONLINE -- the one path to drvr_eject's online branch that no Finder
# takes (OPEN_ITEMS.md 2.38).  A harness tool, not a product.
#
#   mkdir -p build/ejectlive && cd build/ejectlive
#   cmake ../../tools/ejectlive -DCMAKE_TOOLCHAIN_FILE=$RETRO68/m68k-apple-macos/cmake/retro68.toolchain.cmake
#   make
cmake_minimum_required(VERSION 3.10)
project(ejectlive C)
add_application(EjectLive ejectlive.c)
set_target_properties(EjectLive PROPERTIES COMPILE_OPTIONS "-std=c99;-Os;-Wall;-Wno-array-bounds")
