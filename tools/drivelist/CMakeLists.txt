# DriveList: the drive queue of the machine it runs on -- a bench tool for
# a real Macintosh Plus.
#
#   mkdir -p build/drivelist && cd build/drivelist
#   cmake ../../tools/drivelist -DCMAKE_TOOLCHAIN_FILE=$RETRO68/m68k-apple-macos/cmake/retro68.toolchain.cmake
#   make
cmake_minimum_required(VERSION 3.10)
project(drivelist C)
add_application(DriveList drivelist.c)
set_target_properties(DriveList PROPERTIES COMPILE_OPTIONS "-std=c99;-Os;-Wall;-Wno-array-bounds")
