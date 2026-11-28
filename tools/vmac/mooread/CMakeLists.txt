# MOORead: reads chosen blocks of MacMount's drive 7 the way a program
# reads a floppy — status, ioActCount, TagData, the separate tag buffer of
# Control csCode 8, and a checksum of each block — and writes them to
# "MacMount Log" on the volume it was launched from, then quits.  It goes
# in MMLog's place, so panel.py's last step runs it and copies the file
# back as panel-*-log.txt.  Which blocks is chosen by the volume's name:
# Temple of Apshai's, or Frogger's (VERIFIED.md, "A failed MOOF read
# hands back what the Sony driver read").
#
#   mkdir -p build/mooread && cd build/mooread
#   cmake ../../tools/vmac/mooread -DCMAKE_TOOLCHAIN_FILE=$RETRO68/m68k-apple-macos/cmake/retro68.toolchain.cmake
#   make
#   python3 tools/vmac/panel.py --system 7 --mem 4M --compressed \
#       --image fixtures/real/TempleOfApshai.moof \
#       --log-app build/mooread/MOORead.bin --work .tmp/run-mooread
cmake_minimum_required(VERSION 3.10)
project(MOORead C)
add_application(MOORead mooread.c)
set_target_properties(MOORead PROPERTIES COMPILE_OPTIONS "-std=gnu99;-Os")
