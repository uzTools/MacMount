# MMTouch: a program that writes to the volume it was launched from
# whenever it is given time, and logs when.  A harness tool, not a
# product: tools/vmac/volimg.py --writer runs it behind the panel while a
# volume is being made into an image, to measure whether anything else
# gets the processor during the copy (decision 58).
#
#   mkdir -p build/mmtouch && cd build/mmtouch
#   cmake ../../tools/vmac/mmtouch -DCMAKE_TOOLCHAIN_FILE=$RETRO68/m68k-apple-macos/cmake/retro68.toolchain.cmake
#   make
cmake_minimum_required(VERSION 3.10)
project(mmtouch C)
add_application(MMTouch mmtouch.c mmtouch.r)
set_target_properties(MMTouch PROPERTIES COMPILE_OPTIONS "-std=c99;-Os;-Wall;-Wno-array-bounds")
