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
project(macmount-mac C ASM)

set(CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)

file(GLOB CORE_SRC ${CORE_DIR}/src/*.c)

include_directories(${CORE_DIR}/include ${CORE_DIR}/src ${CORE_DIR}/testdrvr)

# The .MacMount driver, built by the top-level Makefile and carried in the
# application's resource fork so OpenDriver can find it by name.  Copied
# next to the .r file because Rez's $$read resolves relative to where it
# runs, not to the source tree.
set(DRIVER_BIN ${CMAKE_CURRENT_BINARY_DIR}/MacMount.drvr)
add_custom_command(
    OUTPUT ${DRIVER_BIN}
    COMMAND ${CMAKE_COMMAND} -E copy
            ${CORE_DIR}/build/m68k/MacMount.drvr ${DRIVER_BIN}
    DEPENDS ${CORE_DIR}/build/m68k/MacMount.drvr)
add_custom_target(driver_bin DEPENDS ${DRIVER_BIN})

# The .MMDefer test driver, the same way.  Only MMProbe carries it: it
# exists to make the host answer a tick late so that one branch of
# .MacMount executes at all (OPEN_ITEMS 2.1), and nothing the control
# panel installs should ever contain it.
set(DEFER_BIN ${CMAKE_CURRENT_BINARY_DIR}/MMDefer.drvr)
add_custom_command(
    OUTPUT ${DEFER_BIN}
    COMMAND ${CMAKE_COMMAND} -E copy
            ${CORE_DIR}/build/m68k/MMDefer.drvr ${DEFER_BIN}
    DEPENDS ${CORE_DIR}/build/m68k/MMDefer.drvr)
add_custom_target(defer_bin DEPENDS ${DEFER_BIN})

# The core is the same C the host tests run, with no Toolbox in it.  It is
# compiled here without -mpcrel: this is an application, it has an A5
# world, and only the driver needs position independence.
# Rez reads the driver binaries with $$read, and CMake cannot see that
# from the .r files.  Without these, the application keeps whichever
# driver it was first built with: it rebuilds, it links, it runs, and it
# is testing a driver from an hour ago.  That cost five runs and two
# wrong conclusions — the copy in build-mac was current and the copy
# INSIDE the application was not.
set_source_files_properties(mm_driver.r PROPERTIES OBJECT_DEPENDS ${DRIVER_BIN})
set_source_files_properties(mm_defer.r  PROPERTIES OBJECT_DEPENDS ${DEFER_BIN})

add_application(MMProbe mm_probe.c mm_mac.c mm_extfs.S ${CORE_SRC}
                mm_driver.r mm_defer.r)
add_dependencies(MMProbe_APPL driver_bin defer_bin)

include_directories(${CORE_DIR}/driver)

# -Wno-array-bounds: the low-memory globals are dereferences of literal
# addresses — LMGetFCBSPtr is *(Ptr*)0x034E — and GCC reads every one of
# them as an array subscript outside its object.  It is right about the C
# and wrong about the machine, and there is no other way to reach them.
set_target_properties(MMProbe PROPERTIES
    COMPILE_OPTIONS "-std=c99;-Os;-Wall;-Wextra;-Wno-array-bounds")
