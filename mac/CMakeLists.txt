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
# Rez reads the driver binaries with $$read and nothing here can express
# that: OBJECT_DEPENDS on the .r files was tried and does nothing.  The
# top-level Makefile deletes the Rez output before every build instead,
# and the comment there says what happens when a driver is left off that
# list.
add_application(MMProbe mm_probe.c mm_mac.c mm_extfs.S ${CORE_SRC}
                mm_driver.r mm_defer.r)
add_dependencies(MMProbe_APPL driver_bin defer_bin)

# The installer: an application that carries the control panel in its own
# resource fork and puts it where each System keeps control panels.
#
# The cdev binary is copied next to the .r file for the same reason the
# drivers are: Rez's $$read resolves relative to where Rez runs.  And the
# same trap applies — nothing here expresses "this .r depends on that
# binary", so the top-level Makefile deletes the Rez output every build.
# BOTH panels: the ordinary one and the one built without the trap
# patches.  Rez reads them with $$read and dies -- with a segmentation
# fault rather than a message -- if one is missing, which is how this
# comment came to be written.
set(CDEV_BIN ${CMAKE_CURRENT_BINARY_DIR}/MacMount.bin)
set(CDEV_BIN_NODRAG ${CMAKE_CURRENT_BINARY_DIR}/MacMount-nodrag.bin)
add_custom_command(
    OUTPUT ${CDEV_BIN}
    COMMAND ${CMAKE_COMMAND} -E copy
            ${CORE_DIR}/build/m68k/MacMount.bin ${CDEV_BIN}
    DEPENDS ${CORE_DIR}/build/m68k/MacMount.bin)
add_custom_command(
    OUTPUT ${CDEV_BIN_NODRAG}
    COMMAND ${CMAKE_COMMAND} -E copy
            ${CORE_DIR}/build/m68k/MacMount-nodrag.bin ${CDEV_BIN_NODRAG}
    DEPENDS ${CORE_DIR}/build/m68k/MacMount-nodrag.bin)

# And the siblings the installer carries, which do NOT come out of this
# tree's build: each is a released artifact of another repository, pinned
# by tag and digest in vendor/SIBLINGS and committed beside it.  The
# top-level Makefile checks the digests before any of this runs
# (`fetch-siblings-check`), so by the time Rez reads these bytes they
# have been shown to be the ones the manifest names.
#
# Copied here for the same reason the cdev is: $$read resolves relative
# to where Rez runs.  One loop rather than a block each, so that a third
# sibling is a name in a list.
set(SIBLING_BINS)
foreach(sibling CDFileAccess.bin MFSFileAccess.bin)
    set(SIBLING_OUT ${CMAKE_CURRENT_BINARY_DIR}/${sibling})
    add_custom_command(
        OUTPUT ${SIBLING_OUT}
        COMMAND ${CMAKE_COMMAND} -E copy
                ${CORE_DIR}/vendor/${sibling} ${SIBLING_OUT}
        DEPENDS ${CORE_DIR}/vendor/${sibling})
    list(APPEND SIBLING_BINS ${SIBLING_OUT})
endforeach()

add_custom_target(cdev_bin DEPENDS ${CDEV_BIN} ${CDEV_BIN_NODRAG}
                                   ${SIBLING_BINS})

add_application(MMInstaller mm_installer.c mm_install.c ${CORE_SRC}
                mm_installer.r)
add_dependencies(MMInstaller_APPL cdev_bin)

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
add_application(MMLog mm_logapp.c mm_mac.c ${CORE_SRC})

set_target_properties(MMLog PROPERTIES
    COMPILE_OPTIONS "-std=c99;-Os;-Wall;-Wextra;-Wno-array-bounds")
