# The Mac test applications.
#
# Deliberately not the cdev.  The interface gives an illusion of progress
# and teaches nothing until a volume mounts; these exist to answer the
# questions that can only be answered on the machine itself, and each one
# reports by drawing on the screen because a Mac with no Finder has no
# other way to tell anybody anything.
#
#   mkdir build-mac && cd build-mac
#   cmake ../mac -DCMAKE_TOOLCHAIN_FILE=$RETRO68/m68k-apple-macos/cmake/retro68.toolchain.cmake
#   make

cmake_minimum_required(VERSION 3.10)
project(macmount-mac C)

set(CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)

file(GLOB CORE_SRC ${CORE_DIR}/src/*.c)

include_directories(${CORE_DIR}/include ${CORE_DIR}/src)

# The core is the same C the host tests run, with no Toolbox in it.  It is
# compiled here without -mpcrel: this is an application, it has an A5
# world, and only the driver needs position independence.
add_application(MMProbe mm_probe.c ${CORE_SRC})

set_target_properties(MMProbe PROPERTIES
    COMPILE_OPTIONS "-std=c99;-Os;-Wall;-Wextra")
