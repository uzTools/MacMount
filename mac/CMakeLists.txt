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

cmake_minimum_required(VERSION 3.12)
project(macmount-mac C ASM)

set(CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)

file(GLOB CORE_SRC CONFIGURE_DEPENDS ${CORE_DIR}/src/*.c ${CORE_DIR}/src/*.S)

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
# Rez reads the driver binaries with $$read and nothing here can express
# that: OBJECT_DEPENDS on the .r files was tried and does nothing.  The
# top-level Makefile deletes the Rez output before every build instead,
# and the comment there says what happens when a driver is left off that
# list.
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

# MMLog — the companion log reader, the app CLAUDE.md's "no printf
# debugging" rule has been promising since the first commit.
#
# It carries no DRVR resource, and that is the design rather than an
# omission: it reads the log of a driver that is ALREADY installed, and
# an app that opened .MacMount itself would allocate fresh storage and
# show a one-line log, destroying the evidence it was run to collect.
# So the two .r files above belong to MMProbe and must not be added here.
#
# mm_mac.c comes along for two functions — find the installed driver, and
# read its ring — and brings the core with it because it is one
# translation unit.  That is the same layer the panel and the probe share
# (decision 12); a second copy of the Status call, in the app, would be a
# second thing to keep in step with the driver.
# mm_logapp.r is its SIZE, measured (VERIFIED.md, under MultiFinder): Retro68's own
# asks for 1024K and MultiFinder at 1 MB could not give it.
add_application(MMLog mm_logapp.c mm_mac.c mm_logapp.r ${CORE_SRC})

set_target_properties(MMLog PROPERTIES
    COMPILE_OPTIONS "-std=c99;-Os;-Wall;-Wextra;-Wno-array-bounds")

# MMOpen — what a double-clicked image opens: it calls the installed
# panel's own code (mac/mm_open.h) and carries none of it.
add_application(MMOpen CREATOR "MMnt" mm_openapp.c mm_openapp.r)
set_target_properties(MMOpen PROPERTIES
    COMPILE_OPTIONS "-std=gnu99;-Os;-Wall;-Wextra;-Wno-array-bounds;-Wno-multichar")
target_link_options(MMOpen PRIVATE -Wl,--mac-single -Wl,--mac-strip-macsbug)
