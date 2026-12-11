# macmount — Makefile
#
#   make test    build and run the host test suite over the fixtures
#   make m68k    cross-compile the core and the .MacMount driver skeleton
#   make check   both, which is what CI runs
#
# The core must compile clean on the host and for m68k with warnings as
# errors.  Those are two different compilers disagreeing about the same
# code, and every time they have disagreed so far the m68k one was right.

CC      ?= gcc
CFLAGS  ?= -O2 -g
WARN     = -std=c99 -Wall -Wextra -Wshadow -Wconversion -Wvla -Wpointer-arith \
           -Wstrict-prototypes -Wmissing-prototypes -pedantic -Werror
INC      = -Iinclude -Isrc

BUILD   ?= build

CORE_SRC = $(wildcard src/*.c)
# The core's 68000 assembly (src/*.S): a 68000 runs it in place of the
# C it names, which every other machine runs (src/mm_moof_68k.S).
CORE_ASM = $(wildcard src/*.S)
CORE_OBJ = $(patsubst src/%.c,$(BUILD)/%.o,$(CORE_SRC))
CORE_HDR = include/macmount.h include/mm_images.h $(wildcard src/*.h)

TEST_SRC = $(wildcard tests/unit_*.c)
TEST_BIN = $(BUILD)/unit_tests

# --------------------------------------------------- m68k, running

# The core is written for a big-endian 32-bit machine, and x86 is neither.
# m68k-linux plus qemu-m68k runs the whole suite on one, which is how the
# both-endian ISO 9660 fields and every 32-bit assumption get checked
# rather than reasoned about.
#
# What this tier does not prove: it is a 68020, so misaligned access does
# not fault the way a 68000's does.  The alignment sanitizer in ci.sh
# covers that, and the Retro68 build covers the 68000 instruction set.
M68KL_CC   ?= m68k-linux-gnu-gcc
QEMU_M68K  ?= qemu-m68k
M68KL_BUILD = $(BUILD)/m68k-linux

# ---------------------------------------------------------------- m68k

RETRO68 ?= /opt/Retro68-build/toolchain
M68K_CC  = $(RETRO68)/bin/m68k-apple-macos-gcc
M68K_LD  = $(RETRO68)/bin/m68k-apple-macos-ld
M68K_OC  = $(RETRO68)/bin/m68k-apple-macos-objcopy
M68K_NM  = $(RETRO68)/bin/m68k-apple-macos-gcc-nm
M68K_OD  = $(RETRO68)/bin/m68k-apple-macos-objdump

# -mpcrel is not an optimisation here, it is the whole reason this links.
# A DRVR resource is loaded at whatever address the system heap had free
# and is never relocated, so an absolute address baked into the code is a
# crash.  It also keeps GCC from emitting the A5-relative references it
# uses for globals by default, which a driver has no A5 to resolve.
M68K_WARN  = -std=c99 -Wall -Wextra -Wshadow -Wconversion -Wvla -pedantic -Werror
#
# -ffreestanding is not decoration.  Without it GCC recognises the byte
# loops in mm_bytes.h as memset and memcpy and emits calls to them — a
# libc dependency appearing in code written specifically not to have one,
# invisible until something links the whole core rather than the handful
# of functions the driver reaches.  The m68k-core target below links
# everything, with no library at all, so it stays that way.
#
# -fno-store-merging keeps byte stores bytes.  GCC may join two adjacent
# byte stores into one word store, and at an odd address a 68000 takes an
# address error -- the byte-wise rule, broken by the compiler rather than
# by us.  The Debian GCC 14 m68k compiler did it to a byte pointer even under
# -mstrict-align.  The Retro68 GCC here merges only struct fields it knows
# are even, which is safe, so today the flag costs bytes (16 of .MacMount,
# no mount slot at the floor -- VERIFIED.md) and fixes nothing; it is there
# so a toolchain upgrade cannot change that silently.
M68K_FLAGS = -Os -mpcrel -fno-common -ffreestanding -ffunction-sections \
             -fdata-sections -fomit-frame-pointer -fno-store-merging \
             -DMM_NO_LIBC=1
M68K_BUILD = $(BUILD)/m68k

DRVR_SRC = driver/mm_drvr.c
DRVR_OBJ = $(M68K_BUILD)/mm_drvr.o $(M68K_BUILD)/mm_drvr_header.o \
           $(patsubst src/%.c,$(M68K_BUILD)/%.o,$(CORE_SRC))

# The .MMDefer test driver.  Not shipped and not linked into anything the
# control panel installs: the probe carries it, and only the probe.  It
# reaches no core code at all, which is why the object list is two files.
DEFER_OBJ = $(M68K_BUILD)/mm_defer.o $(M68K_BUILD)/mm_defer_header.o

# ---------------------------------------------------------------- host

all: $(TEST_BIN)

$(BUILD) $(M68K_BUILD):
	mkdir -p $@

$(BUILD)/%.o: src/%.c $(CORE_HDR) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(INC) -c $< -o $@

$(TEST_BIN): $(TEST_SRC) $(CORE_OBJ) $(CORE_HDR) tests/mm_test.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(INC) -Itests $(TEST_SRC) $(CORE_OBJ) -o $@

fixtures: tools/make_fixtures.py
	python3 tools/make_fixtures.py fixtures

test: $(TEST_BIN)
	$(TEST_BIN) fixtures

# --------------------------------------------------- m68k, running

$(M68KL_BUILD):
	mkdir -p $@

$(M68KL_BUILD)/unit_tests: $(TEST_SRC) $(CORE_SRC) $(CORE_ASM) $(CORE_HDR) \
                           tests/mm_test.h | $(M68KL_BUILD)
	$(M68KL_CC) $(WARN) -O2 -g -static $(INC) -Itests \
	    $(TEST_SRC) $(CORE_SRC) $(CORE_ASM) -o $@

m68ktest: $(M68KL_BUILD)/unit_tests
	$(QEMU_M68K) $(M68KL_BUILD)/unit_tests fixtures

# The MOOF data field's 68000 assembly against the C it replaces, on every
# track of every MOOF in fixtures/real (tools/moof_same.c).  Nothing to
# compare where fixtures/real holds no MOOF.
MOOF_SAME = $(M68KL_BUILD)/moof_same

$(MOOF_SAME)_asm: tools/moof_same.c $(CORE_SRC) $(CORE_ASM) $(CORE_HDR) \
                  | $(M68KL_BUILD)
	$(M68KL_CC) $(WARN) -O2 -static $(INC) $< $(CORE_SRC) $(CORE_ASM) -o $@

$(MOOF_SAME)_c: tools/moof_same.c $(CORE_SRC) $(CORE_HDR) | $(M68KL_BUILD)
	$(M68KL_CC) $(WARN) -O2 -static -DMM_MOOF_C_GROUPS $(INC) $< \
	    $(CORE_SRC) -o $@

.PHONY: moofsame
moofsame: $(MOOF_SAME)_asm $(MOOF_SAME)_c
	sh tools/moof_same.sh $(QEMU_M68K) $(MOOF_SAME)

# ---------------------------------------------------------------- m68k

$(M68K_BUILD)/%.o: src/%.c $(CORE_HDR) | $(M68K_BUILD)
	$(M68K_CC) $(M68K_WARN) $(M68K_FLAGS) $(INC) -c $< -o $@

$(M68K_BUILD)/%.o: src/%.S | $(M68K_BUILD)
	$(M68K_CC) -c $< -o $@

# Extra defines for the DRIVER, the way MAC_DEFS does it for mac/ -- and
# through a stamp for the same reason, which that comment paid an hour to
# learn: Make decides by timestamp and cannot see a flag, so a rebuild
# with a different define leaves the old object in place and links the
# old code, silently.
#
# What it is for today is MM_DRVR_EJECTABLE (1, 2, 3), the variants in
# OPEN_ITEMS.md 2.38: `make eject-variant`, `eject-variant2`, `eject-variant3`.
DRVR_DEFS ?=

$(M68K_BUILD)/drvr_defs.stamp: force | $(M68K_BUILD)
	@echo '$(DRVR_DEFS)' | cmp -s - $@ 2>/dev/null \
	    || echo '$(DRVR_DEFS)' > $@

$(M68K_BUILD)/mm_drvr.o: driver/mm_drvr.c driver/mm_drvr.h $(CORE_HDR) \
                         $(M68K_BUILD)/drvr_defs.stamp | $(M68K_BUILD)
	$(M68K_CC) $(LOWMEM_WARN) $(M68K_FLAGS) $(DRVR_DEFS) $(INC) -Idriver -c $< -o $@

$(M68K_BUILD)/mm_drvr_header.o: driver/mm_drvr_header.S \
                                $(M68K_BUILD)/drvr_defs.stamp | $(M68K_BUILD)
	$(M68K_CC) $(DRVR_DEFS) -c $< -o $@

$(M68K_BUILD)/mm_defer.o: testdrvr/mm_defer.c testdrvr/mm_defer.h \
                          | $(M68K_BUILD)
	$(M68K_CC) $(M68K_WARN) $(M68K_FLAGS) $(INC) -Itestdrvr -c $< -o $@

$(M68K_BUILD)/mm_defer_header.o: testdrvr/mm_defer_header.S | $(M68K_BUILD)
	$(M68K_CC) -c $< -o $@

# Held to the same two properties as the shipped driver, because it is
# the same kind of object and its failure mode is the same hung machine.
$(M68K_BUILD)/MMDefer.drvr: $(DEFER_OBJ) driver/drvr.ld
	$(M68K_LD) -T driver/drvr.ld --defsym DRVR_BASE=0 --gc-sections \
	    $(DEFER_OBJ) -o $(M68K_BUILD)/defer_at_0.elf
	$(M68K_LD) -T driver/drvr.ld --defsym DRVR_BASE=0x40000 --gc-sections \
	    $(DEFER_OBJ) -o $(M68K_BUILD)/defer_at_40000.elf
	$(M68K_OC) -O binary $(M68K_BUILD)/defer_at_0.elf $@
	$(M68K_OC) -O binary $(M68K_BUILD)/defer_at_40000.elf \
	    $(M68K_BUILD)/defer_moved.bin
	cmp $@ $(M68K_BUILD)/defer_moved.bin \
	    || (echo "FAIL: .MMDefer is not position-independent" >&2; exit 1)
	python3 tools/check_driver.py $(M68K_BUILD)/defer_at_0.elf $@ \
	    --name .MMDefer

# No libgcc.  The 68000 has no 32-bit divide and no 32x32 multiply, so
# GCC calls __udivsi3, __umodsi3 and __mulsi3 — which the extent map needs
# on every block lookup — and libgcc's versions call each other with
# absolute addresses because it is not built -mpcrel.  src/mm_runtime.c
# supplies those three, compiled like everything else here.  A link that
# fails on a fourth is telling you new arithmetic appeared in driver-bound
# code; read it rather than adding -lgcc.

# Linked twice at two different text addresses.  If the two raw binaries
# are identical the code contains no absolute addresses, which is the
# property a DRVR actually needs and the one a warning flag cannot check.
$(M68K_BUILD)/MacMount.drvr: $(DRVR_OBJ) driver/drvr.ld
	$(M68K_LD) -T driver/drvr.ld --defsym DRVR_BASE=0 --gc-sections \
	    $(DRVR_OBJ) -o $(M68K_BUILD)/drvr_at_0.elf
	$(M68K_LD) -T driver/drvr.ld --defsym DRVR_BASE=0x40000 --gc-sections \
	    $(DRVR_OBJ) -o $(M68K_BUILD)/drvr_at_40000.elf
	$(M68K_OC) -O binary $(M68K_BUILD)/drvr_at_0.elf $@
	$(M68K_OC) -O binary $(M68K_BUILD)/drvr_at_40000.elf \
	    $(M68K_BUILD)/drvr_moved.bin
	cmp $@ $(M68K_BUILD)/drvr_moved.bin \
	    || (echo "FAIL: driver is not position-independent" >&2; exit 1)
	python3 tools/check_driver.py $(M68K_BUILD)/drvr_at_0.elf $@ \
	    $(M68K_BUILD)/mm_runtime.o

# The driver reaches only a few core functions, and --gc-sections drops
# the rest, so building it proves less than it looks.  This links every
# core object with no library and no dead-code elimination: if anything in
# the core has picked up an outside dependency, it fails here.
#
# AND IT IS COMPILED WITHOUT -mpcrel, which is the one difference from
# everything else on this target and is worth the paragraph.
#
# What this link is for is the paragraph above M68K_FLAGS: -ffreestanding
# stops GCC turning the byte loops in mm_bytes.h back into calls to
# memcpy and memset, and a link of the WHOLE core against no library is
# the only thing that would notice if it ever stopped working.  That is a
# question about SYMBOLS.
#
# -mpcrel makes it also a question about DISTANCE, and the core has
# outgrown the answer: a 68000 PC-relative reference reaches 32 KB, the
# core is past 38, and one merged string section is referenced from both
# ends of it.  So the link began failing on `relocation truncated to fit`
# — which says nothing about dependencies, and would have been read as
# this check going off.
#
# Nothing ships this configuration.  What ships is the driver and the two
# cdevs, each linked --gc-sections from the objects that ARE built
# -mpcrel, each linked twice at two addresses and compared byte for byte,
# and each put through tools/check_driver.py.  Position independence is
# proved there, on the artifacts that need it, and this check goes back
# to proving the one thing it was written for.
CORE_M68K_OBJ  = $(patsubst src/%.c,$(M68K_BUILD)/%.o,$(CORE_SRC)) \
                 $(patsubst src/%.S,$(M68K_BUILD)/%.o,$(CORE_ASM))
CORE_ABS_OBJ   = $(patsubst src/%.c,$(M68K_BUILD)/abs/%.o,$(CORE_SRC)) \
                 $(patsubst src/%.S,$(M68K_BUILD)/abs/%.o,$(CORE_ASM))
M68K_FLAGS_ABS = $(filter-out -mpcrel,$(M68K_FLAGS))

$(M68K_BUILD)/abs:
	mkdir -p $@

$(M68K_BUILD)/abs/%.o: src/%.c $(CORE_HDR) | $(M68K_BUILD)/abs
	$(M68K_CC) $(M68K_WARN) $(M68K_FLAGS_ABS) $(INC) -c $< -o $@

$(M68K_BUILD)/abs/%.o: src/%.S | $(M68K_BUILD)/abs
	$(M68K_CC) -c $< -o $@

$(M68K_BUILD)/core_complete.elf: $(CORE_ABS_OBJ) driver/drvr.ld
	$(M68K_LD) -T driver/drvr.ld --defsym DRVR_BASE=0 \
	    --entry=mm_detect $(CORE_ABS_OBJ) -o $@

# ------------------------------------------------- the control panel

# A cdev is a code resource, and every constraint the driver has it has
# too: loaded wherever the heap had room, never relocated, and running in
# somebody else's A5 world.  So it is built the same way — -mpcrel, no
# library, linked twice at two addresses and the raw binaries compared —
# rather than through Retro68's application format, which puts a
# relocation stub at offset zero where the Control Panel expects code.
#
# -Wno-array-bounds, for mac/ AND for the driver: the low-memory globals
# are dereferences of literal addresses, LMGetFCBSPtr is *(Ptr*)0x034E,
# and GCC reads every one as a subscript outside its object.  It is right
# about the C and wrong about the machine, and there is no other way to
# reach them.
#
# IT USED TO SAY "only for mac/", and that was true by accident rather
# than by design.  driver/mm_drvr.c has walked the VCB queue since
# drvr_eject was written; it compiled because GCC left that walk behind
# a call boundary it would not fold.  The moment a second walk was
# inlined into Prime the same dereference became visible and the build
# stopped.  A warning suppressed by luck is not suppressed, so the
# exemption is stated where it applies.
LOWMEM_WARN = $(M68K_WARN) -Wno-array-bounds
MAC_WARN = $(LOWMEM_WARN)
MAC_INC  = $(INC) -Idriver -Imac -Ifinderdrop -I$(M68K_BUILD)

# The panel's messages: mac/mm_strings.txt is where they are written, and
# this makes the enum mm_cdev.c numbers them by and the 'STR#' Rez puts
# them in (MACOS-NOTES.md, "a cdev's code past about 75 KB", is why
# they left the code).
$(M68K_BUILD)/mm_strings.h $(M68K_BUILD)/mm_strings.r: mac/mm_strings.txt \
                                                    tools/make_strings.py
	@mkdir -p $(M68K_BUILD)
	python3 tools/make_strings.py mac/mm_strings.txt $(M68K_BUILD)

# The drag library (finderdrop/README.md), and everything its two halves
# are built from: its own header, and the configuration MacMount hands it.
DRAG_HDR = finderdrop/fdrop.h

# WHICH OF THE LIBRARY IS BUILT, said once and handed to everything that
# reads it: the library's two halves, and mac/mm_cdev.c, because
# finderdrop/fdrop.h has static inline functions that read the same
# switches (fdrop_can_drop is one) and a host built with other values is
# asking about a library it was not linked with.
#
# The panel leaves out what a control panel can never reach
# (finderdrop/README.md, "Build switches"):
#
#   FDROP_SYSTEMS_1_1_TO_2_0=0  Systems 1.1 to 3.2, whose Finders drag
#                               through the ROM (with FDROP_SYSTEMS_2_1_TO_3_2,
#                               which means nothing without it).  There is
#                               no cdev before System 4.0.
#   FDROP_ROM_64K=0             the 64K ROM of the Macintosh 128K and 512K.
#                               The floor is System 4.1 on a Plus ROM.
#
# What is left is the route for Systems 3.3 to 6.0.8, the Drag Manager,
# and the Plus ROM and later -- everything the panel ran on before.
#
# NODRAG_DEFS is the other panel's: no sender at all.  FDROP_ROM_64K
# belongs to the sender, so with both routes off it changes no byte and
# is not passed.
DRAG_DEFS   = -DFDROP_SYSTEMS_1_1_TO_2_0=0 -DFDROP_ROM_64K=0
NODRAG_DEFS = -DFDROP_SYSTEMS_1_1_TO_2_0=0 -DFDROP_SYSTEMS_3_3_TO_6_0_8=0

$(M68K_BUILD)/mm_mac.o: mac/mm_mac.c mac/mm_mac.h driver/mm_drvr.h \
                        $(CORE_HDR) $(M68K_BUILD)/mac_defs.stamp | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_DEFS) $(MAC_INC) -c $< -o $@

$(M68K_BUILD)/mm_expand.o: mac/mm_expand.c mac/mm_expand.h mac/mm_mac.h \
                           driver/mm_drvr.h $(CORE_HDR) | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_INC) -c $< -o $@

# MAC_DEFS is for diagnostic builds and is empty in every ordinary one.
# It reaches mm_cdev.o and mm_mac.o; a define read in any other file is
# compiled out without a word.
# -DMM_CDEV_SCREEN_MARKS=1 makes the panel paint its progress up the left
# edge of the screen, which is the only thing that can be read back off a
# machine the panel has stopped -- see mm_cdev_mark in mac/mm_cdev.c.
MAC_DEFS ?=

# The flag is a DEPENDENCY, through a stamp file that only changes when
# its contents do.
#
# Make decides by timestamp and cannot see a flag, so `make cdev
# MAC_DEFS=...` after an ordinary build leaves the old object in place and
# links the old code, silently.  That is not a hypothetical: it cost a run
# on a real emulated machine, which reproduced the fault it was built to
# diagnose and produced no diagnosis, because the diagnostic was not in
# the binary.  An hour to find out.
.PHONY: force
$(M68K_BUILD)/mac_defs.stamp: force | $(M68K_BUILD)
	@echo '$(MAC_DEFS)' | cmp -s - $@ 2>/dev/null \
	    || echo '$(MAC_DEFS)' > $@

$(M68K_BUILD)/mm_cdev.o: mac/mm_cdev.c mac/mm_mac.h mac/mm_capmod.h \
                         mac/mm_hsmod.h \
                         mac/mm_exmod.h mac/mm_txmod.h $(DRAG_HDR) \
                         mac/mm_icons.h $(M68K_BUILD)/mm_strings.h \
                         driver/mm_drvr.h \
                         $(CORE_HDR) $(M68K_BUILD)/mac_defs.stamp \
                         | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_DEFS) $(DRAG_DEFS) \
	    $(MAC_INC) -c $< -o $@

$(M68K_BUILD)/mm_cdev_entry.o: mac/mm_cdev_entry.S | $(M68K_BUILD)
	$(M68K_CC) -c $< -o $@

# The drag sender: a C half and an assembly half that must stay together,
# because the assembly holds every byte of state the C uses and both
# address it PC-relative.  A trap patch has no A5 world to reach a global
# through, so there is nowhere else it could live.
$(M68K_BUILD)/fdrop.o: finderdrop/fdrop.c $(DRAG_HDR) \
                         $(M68K_BUILD)/mac_defs.stamp | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_DEFS) $(DRAG_DEFS) \
	    $(MAC_INC) -c $< -o $@

# The include paths, because the assembly takes the three switches' defaults
# and the diagnostic words' count from finderdrop/fdrop.h rather than
# repeating them: a .S file goes through the C preprocessor, and the
# header's C half is guarded with __ASSEMBLER__.  One number, in one
# place, for both halves.
$(M68K_BUILD)/fdrop_asm.o: finderdrop/fdrop.S $(DRAG_HDR) \
                             $(M68K_BUILD)/mac_defs.stamp | $(M68K_BUILD)
	$(M68K_CC) $(MAC_DEFS) $(DRAG_DEFS) -Ifinderdrop -Imac -Iinclude \
	    -c $< -o $@

# mm_log.o is pulled to the FRONT of the core objects, and that is not
# cosmetic: it is what makes this link.
#
# -mpcrel gives a 16-bit displacement, so a call can reach about 32 KB.
# The cdev is 38 KB and mm_cdev.o is first, so an object at the far end
# of the core is out of reach from the panel's own code -- and mm_log.o
# was 11th of 18, about 30 KB away, which put `do_mount`'s reference to
# `mm_log_tail` just past the edge: "relocation truncated to fit,
# R_68K_PC16".  The panel calls the log directly (say_logged, driver_log),
# so it belongs next to the panel rather than in alphabetical order.
#
# This buys room; it does not remove the limit.  The next thing that
# grows the cdev may move a different pair apart, and the answer then is
# to look at which two and why -- not to shuffle blindly.
# THE EXPANSION MODULE, 'MMex' (0): the codecs and the expansion
# engine, linked as a code resource of their own and loaded only while
# Mount expands (mac/mm_exmod.h).  These are taken OUT of the panel's
# link, so a call that bypasses the module's table fails to link rather
# than quietly putting seven kilobytes back.
EXMOD_CORE = mm_dart_rle mm_lzhuf mm_image_expand mm_adc \
             mm_inflate mm_codec
EXMOD_OBJ  = $(M68K_BUILD)/mm_exmod.o $(M68K_BUILD)/mm_offer.o \
             $(M68K_BUILD)/mm_expand.o \
             $(patsubst %,$(M68K_BUILD)/%.o,$(EXMOD_CORE)) \
             $(M68K_BUILD)/mm_mac.o \
             $(filter-out $(patsubst %,$(M68K_BUILD)/%.o,$(EXMOD_CORE)),\
                          $(CORE_M68K_OBJ))

$(M68K_BUILD)/mm_offer.o: mac/mm_offer.c mac/mm_exmod.h mac/mm_expand.h \
                          mac/mm_mac.h $(M68K_BUILD)/mm_strings.h \
                          $(CORE_HDR) | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_INC) -c $< -o $@

$(M68K_BUILD)/mm_exmod.o: mac/mm_exmod.c mac/mm_exmod.h mac/mm_expand.h \
                          mac/mm_mac.h $(CORE_HDR) | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_INC) -c $< -o $@

# THE CAPTURE MODULE, 'MMcp' (0): detection, every container parser, the
# file system probes, the host volume walks and the capture and mount
# that drive them (mac/mm_capmod.h).  mm_mac.o is in BOTH links: the
# panel keeps the small calls it makes on every refresh, the module the
# capture, and --gc-sections leaves each only what it reaches.  That
# cannot stop a call from the panel straight to the capture, so the
# panel's link is checked for the symbols that would mean one did.
#
# The runtime's arithmetic goes in the MIDDLE, after mm_mac: every object
# calls it, and at the module's far end it was 32410 bytes from mm_mac's
# calls, past a 16-bit displacement's margin, while at the front it is
# out of reach of mm_text at the back (ARCHAEOLOGY.md, mac/cdev.ld).
CAPMOD_OBJ = $(M68K_BUILD)/mm_capmod.o $(M68K_BUILD)/mm_mac.o \
             $(M68K_BUILD)/mm_runtime.o \
             $(filter-out $(M68K_BUILD)/mm_runtime.o \
                          $(patsubst %,$(M68K_BUILD)/%.o,$(EXMOD_CORE)),\
                          $(CORE_M68K_OBJ))

$(M68K_BUILD)/mm_capmod.o: mac/mm_capmod.c mac/mm_capmod.h mac/mm_mac.h \
                           driver/mm_drvr.h $(CORE_HDR) | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_INC) -c $< -o $@

# One rule for both modules: linked at 0 and at 0x40000 and compared, a
# code resource being never relocated, and checked for data.
MODULE_LINK = \
	$(M68K_LD) -T mac/module.ld -e $(2) --defsym MODULE_BASE=0 \
	    --gc-sections $(1) -o $(M68K_BUILD)/$(3)_at_0.elf && \
	$(M68K_LD) -T mac/module.ld -e $(2) --defsym MODULE_BASE=0x40000 \
	    --gc-sections $(1) -o $(M68K_BUILD)/$(3)_at_40000.elf && \
	$(M68K_OC) -O binary $(M68K_BUILD)/$(3)_at_0.elf $@ && \
	$(M68K_OC) -O binary $(M68K_BUILD)/$(3)_at_40000.elf \
	    $(M68K_BUILD)/$(3)_moved.bin && \
	{ cmp $@ $(M68K_BUILD)/$(3)_moved.bin \
	  || { echo "FAIL: $(3) is not position-independent" >&2; exit 1; }; } && \
	python3 tools/check_driver.py --code-resource $(M68K_BUILD)/$(3)_at_0.elf && \
	python3 tools/check_margin.py $(M68K_BUILD)/$(3)_at_0.elf \
	    --min $(CDEV_MARGIN_FLOOR)

$(M68K_BUILD)/MacMount.exmod: $(EXMOD_OBJ) mac/module.ld
	$(call MODULE_LINK,$(EXMOD_OBJ),mm_exmod_fill,exmod)

$(M68K_BUILD)/MacMount.capmod: $(CAPMOD_OBJ) mac/module.ld
	$(call MODULE_LINK,$(CAPMOD_OBJ),mm_capmod_fill,capmod)

# THE DECODER, 'MMdc': what a compressed image is mounted through,
# COPIED by the panel into a system-heap block at Mount and called there
# by the driver (mac/mm_dcmod.h).  Each is the core whole, of which
# --gc-sections keeps what the entry reaches.
#
# THE CACHE AND THE CODECS ARE SEPARATE RESOURCES, so that the cache is in
# the panel's file once and a mount copies only the codecs its image
# needs: 'MMdc' (0) is mm_demand and the transfer engine, and (1), (2),
# (4) and (8) are ADC, deflate and DART's two methods, the ID being the
# codec's MM_DEMAND_ bit — mac/mm_dccodec.c compiled once per codec.
DCMOD_CODECS = 1 2 4 8 16
DCMOD_BINS   = $(M68K_BUILD)/MacMount.dcmod \
               $(patsubst %,$(M68K_BUILD)/MacMount.dccodec%,$(DCMOD_CODECS))
DCMOD_OBJ    = $(M68K_BUILD)/mm_dcmod.o $(CORE_M68K_OBJ)

$(M68K_BUILD)/mm_dcmod.o: mac/mm_dcmod.c mac/mm_dcmod.h $(CORE_HDR) \
                          | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_INC) -c $< -o $@

$(M68K_BUILD)/MacMount.dcmod: $(DCMOD_OBJ) mac/module.ld
	$(call MODULE_LINK,$(DCMOD_OBJ),mm_dcmod_start,dcmod)

$(M68K_BUILD)/mm_dccodec%.o: mac/mm_dccodec.c $(CORE_HDR) | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_INC) -DMM_DC_CODEC=$* \
	    -c $< -o $@

DCCODEC_LINK = $(M68K_BUILD)/mm_dccodec$*.o $(CORE_M68K_OBJ)

$(M68K_BUILD)/MacMount.dccodec%: $(M68K_BUILD)/mm_dccodec%.o \
                                 $(CORE_M68K_OBJ) mac/module.ld
	$(call MODULE_LINK,$(DCCODEC_LINK),mm_dccodec_entry,dccodec$*)

# THE TEXT MODULE, 'MMtx' (0): the words a row is described in after a
# capture, and the driver's log, read when a mount has failed
# (mac/mm_txmod.h).  mm_text.o is in the panel's link too, for the two
# sentences a refresh writes; --gc-sections keeps only those there.
TXMOD_OBJ = $(M68K_BUILD)/mm_txmod.o $(M68K_BUILD)/mm_text.o \
            $(M68K_BUILD)/mm_log.o $(M68K_BUILD)/mm_mac.o \
            $(M68K_BUILD)/mm_runtime.o $(M68K_BUILD)/mm_bytes.o

$(M68K_BUILD)/mm_txmod.o: mac/mm_txmod.c mac/mm_txmod.h mac/mm_mac.h \
                          driver/mm_drvr.h $(CORE_HDR) | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_INC) -c $< -o $@

$(M68K_BUILD)/MacMount.txmod: $(TXMOD_OBJ) mac/module.ld
	$(call MODULE_LINK,$(TXMOD_OBJ),mm_txmod_fill,txmod)

# The row icons' pixels, as the panel's 'MMic' (0) resource rather than
# its code (mac/mm_icons.h).
$(M68K_BUILD)/MacMount.icons: mac/mm_icons.h tools/icons_blob.py \
                              | $(M68K_BUILD)
	python3 tools/icons_blob.py mac/mm_icons.h $@

# THE HOST MODULE, 'MMhs' (0): the host half of a capture, the walk of
# the host volume's catalog and extents trees (mac/mm_hsmod.h).
HSMOD_OBJ = $(M68K_BUILD)/mm_hsmod.o $(M68K_BUILD)/mm_mac.o \
            $(M68K_BUILD)/mm_runtime.o \
            $(filter-out $(M68K_BUILD)/mm_runtime.o \
                         $(patsubst %,$(M68K_BUILD)/%.o,$(EXMOD_CORE)),\
                         $(CORE_M68K_OBJ))

$(M68K_BUILD)/mm_hsmod.o: mac/mm_hsmod.c mac/mm_hsmod.h mac/mm_mac.h \
                          driver/mm_drvr.h $(CORE_HDR) | $(M68K_BUILD)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_INC) -c $< -o $@

$(M68K_BUILD)/MacMount.hsmod: $(HSMOD_OBJ) mac/module.ld
	$(call MODULE_LINK,$(HSMOD_OBJ),mm_hsmod_fill,hsmod)

# What the panel links of the core: two sentences a refresh writes, and
# the note a Load leaves in the driver's log.
CDEV_CORE_OBJ = $(M68K_BUILD)/mm_log.o $(M68K_BUILD)/mm_text.o \
                $(M68K_BUILD)/mm_runtime.o $(M68K_BUILD)/mm_bytes.o

CDEV_OBJ = $(M68K_BUILD)/mm_cdev_entry.o $(M68K_BUILD)/mm_cdev.o \
           $(M68K_BUILD)/fdrop.o $(M68K_BUILD)/fdrop_asm.o \
           $(M68K_BUILD)/mm_mac.o $(CDEV_CORE_OBJ)

# The panel's link script.  `make names-variant` swaps in a copy that
# keeps MacsBug names in the panel's own code, for a crash read on a
# machine; every other build discards them all (mac/cdev.ld).
CDEV_LD ?= mac/cdev.ld

$(M68K_BUILD)/MacMount.cdev: $(CDEV_OBJ) $(CDEV_LD)
	$(M68K_LD) -T $(CDEV_LD) --defsym CDEV_BASE=0 --gc-sections \
	    $(CDEV_OBJ) -o $(M68K_BUILD)/cdev_at_0.elf
	$(M68K_LD) -T $(CDEV_LD) --defsym CDEV_BASE=0x40000 --gc-sections \
	    $(CDEV_OBJ) -o $(M68K_BUILD)/cdev_at_40000.elf
	$(M68K_OC) -O binary $(M68K_BUILD)/cdev_at_0.elf $@
	$(M68K_OC) -O binary $(M68K_BUILD)/cdev_at_40000.elf \
	    $(M68K_BUILD)/cdev_moved.bin
	cmp $@ $(M68K_BUILD)/cdev_moved.bin \
	    || (echo "FAIL: cdev is not position-independent" >&2; exit 1)
	python3 tools/check_driver.py --code-resource $(M68K_BUILD)/cdev_at_0.elf
	python3 tools/check_margin.py $(M68K_BUILD)/cdev_at_0.elf \
	    --min $(CDEV_MARGIN_FLOOR)
	@if $(M68K_NM) $(M68K_BUILD)/cdev_at_0.elf \
	    | grep -qE ' (mm_mac_capture|mm_mac_capture_open|mm_mac_capture_finish|mm_mac_host_runs|mm_detect|mm_mac_reader|mm_mac_mount|mm_mac_mount_ram|mm_mac_image_scan|mm_mac_image_probe|mm_status_text|mm_format_text|mm_size_text|mm_media_kind|mm_mac_log_read|mm_log_tail)$$'; then \
	    echo "FAIL: the panel calls a module's code directly, not" \
	         "through its table (mac/mm_capmod.h, mac/mm_txmod.h)" >&2; \
	    exit 1; fi
	@size=$$(wc -c < $@); \
	if [ $$size -gt $(CDEV_CODE_CEILING) ]; then \
	    echo "FAIL: the panel's code is $$size bytes, over" \
	         "CDEV_CODE_CEILING ($(CDEV_CODE_CEILING)): past this 6.0.8's" \
	         "MultiFinder at 512 KB stops at Load (MACOS-NOTES.md)." \
	         "Make room before adding." >&2; exit 1; \
	else echo "check_size: the panel's code is $$size bytes," \
	          "$$(( $(CDEV_CODE_CEILING) - size )) under the ceiling"; fi

m68k: $(M68K_BUILD)/MacMount.drvr $(M68K_BUILD)/MMDefer.drvr \
      $(M68K_BUILD)/core_complete.elf \
      $(M68K_BUILD)/MacMount.cdev $(M68K_BUILD)/MacMount.exmod \
      $(M68K_BUILD)/MacMount.capmod $(M68K_BUILD)/MacMount.txmod \
      $(M68K_BUILD)/MacMount.hsmod $(DCMOD_BINS)

# ------------------------------------------------- on a real Macintosh

# The Mac test application, and the probe that runs it under Mini vMac.
# Not part of `check`: it needs an emulator, a ROM and a System 6 image,
# none of which can be committed.  tools/vmac/setup.sh fetches them.
RETRO68_CMAKE = $(RETRO68)/m68k-apple-macos/cmake/retro68.toolchain.cmake

# The driver is carried in the application's resource fork, and Rez only
# reruns when the .r file changes — not when the binary that .r reads
# does.  So a rebuilt driver silently stays out of the application, which
# is a mistake you make once and then spend an hour disbelieving the
# evidence for.  Removing the two products is cheap; wondering is not.
macapp: m68k
	mkdir -p build-mac
	cd build-mac && cmake ../mac \
	    -DCMAKE_TOOLCHAIN_FILE=$(RETRO68_CMAKE) >/dev/null
	# Rez reads the driver binaries with $$read, and no dependency
	# CMake understands expresses that — OBJECT_DEPENDS on the .r file
	# was tried and does nothing.  So the Rez output is deleted and
	# rebuilt every time.  Leave a driver out of this list and the
	# application quietly keeps the copy it was first built with: it
	# rebuilds, it links, it runs, and it is testing an hour-old
	# driver.  That happened twice with .MMDefer, and cost eight runs
	# and four wrong conclusions before the second time was noticed.
	rm -f build-mac/mm_driver.r.rsrc.bin build-mac/mm_defer.r.rsrc.bin \
	      build-mac/MMProbe.bin
	$(MAKE) -C build-mac

# What the host tests cannot answer: where the image file physically is.
# MMProbe reads the same block through the File Manager and through the
# disk's driver at the composed device offset, and compares.
# The panel as a Control Panel document: the code resource, the items,
# the icon and the driver, in one file of type 'cdev'.
#
# Rez runs in build/m68k because $$read resolves relative to where Rez
# runs, and both binaries it reads are there.
$(M68K_BUILD)/MacMount.bin: mac/mm_cdev.r $(M68K_BUILD)/MacMount.cdev \
                            $(M68K_BUILD)/MacMount.drvr \
                            $(M68K_BUILD)/MacMount.exmod \
                            $(M68K_BUILD)/MacMount.capmod \
                            $(M68K_BUILD)/MacMount.txmod \
                            $(M68K_BUILD)/MacMount.hsmod \
                            $(DCMOD_BINS) \
                            $(M68K_BUILD)/MacMount.icons \
                            $(M68K_BUILD)/mm_strings.r \
                            mac/mm_cdev_icons.r
	cd $(M68K_BUILD) && $(RETRO68)/bin/Rez \
	    -I$(RETRO68)/RIncludes -I$(CURDIR)/$(M68K_BUILD) -I$(CURDIR)/mac \
	    $(CURDIR)/mac/mm_cdev.r -o MacMount.bin -t cdev -c MMnt
	# And the two header fields Rez leaves wrong: the bundle bit, without
	# which the Finder never reads the BNDL that is already there, and the
	# NAME, which is a build name here and is not what a Macintosh should
	# call this file.  This is the build WITH the drag sender; make_dist.sh
	# publishes it as MacMount-dragging.bin.  tools/fix_macbinary.py says
	# why both are wrong and why the rename cannot move anything.
	python3 tools/fix_macbinary.py $@ --name "MacMount with dragging"

# ---- and the same panel with no trap patches in it ----
#
# The sender -- the half of finderdrop/fdrop.c that makes dragging work where
# there is no Drag Manager -- is two trap patches and a read of the
# Finder's heap, and it is the most invasive thing this program does.  So
# the installer carries a build without it and lets the user say which
# they want (decision 43).
#
# Nothing is #if-ed out beyond three calls and the static functions only
# they reach (finderdrop/fdrop.c says which): with those gone the sender is
# unreachable and --gc-sections drops it, which is why this is a second
# LINK rather than a second implementation.  No -Wno-unused-function: it
# used to be here, and a host vendoring the library with -Werror had no
# such exemption, so the guards went into fdrop.c instead.  The object
# code is the same either way.
# HOW CLOSE THE PANEL MAY COME to the end of its PC-relative addressing
# range before the build stops.  Not a budget -- a tripwire.  A cdev
# addresses everything as a signed 16-bit displacement, 32767 is the
# whole of it, and ARCHAEOLOGY.md (mac/cdev.ld) records a six-line helper that
# took the margin from 1187 to 51: a link that SUCCEEDED and was one
# edit from "relocation truncated to fit".  Nobody re-measures after a
# change that small, so the build does it.  Raising this number is not
# the fix; that section says what is.
CDEV_MARGIN_FLOOR = 512

# THE PANEL'S CODE HAS A CEILING, and it is a measurement rather than a
# preference.  The code resource is loaded whole for a visit, and under
# 6.0.8's MultiFinder at 512 KB it is what Standard File has to fit
# beside in the desk accessories' memory: 74882 and 75028 bytes measured
# opening it, 76154 stopping the machine at Load ("the Finder file is
# missing or damaged").  So the build refuses to cross the largest size
# known good, and a feature that needs more makes room first — the way
# CDEV_MARGIN_FLOOR holds the addressing margin.  Measured on the panel
# WITH the drag sender, the larger of the two.  MACOS-NOTES.md has the
# fact and VERIFIED.md the runs.
CDEV_CODE_CEILING = 75000

NODRAG = $(M68K_BUILD)/nodrag

$(NODRAG)/fdrop.o: finderdrop/fdrop.c $(DRAG_HDR) \
                     $(M68K_BUILD)/mac_defs.stamp | $(M68K_BUILD)
	@mkdir -p $(NODRAG)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_DEFS) $(NODRAG_DEFS) \
	    $(MAC_INC) -c $< -o $@

# MAC_DEFS here too, and the stamp with it.  The C half of this variant
# gets both a rule above; the assembly half did not, so a diagnostic
# build put FDROP_DIAG_EXTRA's references in one object and left its storage out of
# the other, and the no-drag link failed on an undefined symbol while the
# ordinary one succeeded.  The two halves of the sender are built with
# the same flags or they are not the same sender.
$(NODRAG)/fdrop_asm.o: finderdrop/fdrop.S $(DRAG_HDR) \
                         $(M68K_BUILD)/mac_defs.stamp | $(M68K_BUILD)
	@mkdir -p $(NODRAG)
	$(M68K_CC) $(MAC_DEFS) $(NODRAG_DEFS) -Ifinderdrop -Imac -Iinclude \
	    -c $< -o $@

# And the host's own object, a third time over: mac/mm_cdev.c includes
# finderdrop/fdrop.h, whose inline functions read the switches, so this
# panel's copy is compiled with this panel's values.  It calls none of
# them today and the two objects come out the same bytes; the rule is
# here so that the day it calls one, each panel asks about the library
# it is linked with.  Same prerequisites as the rule it shadows.
$(NODRAG)/mm_cdev.o: mac/mm_cdev.c mac/mm_mac.h mac/mm_capmod.h \
                     mac/mm_hsmod.h \
                     mac/mm_exmod.h mac/mm_txmod.h $(DRAG_HDR) \
                     mac/mm_icons.h $(M68K_BUILD)/mm_strings.h \
                     driver/mm_drvr.h \
                     $(CORE_HDR) $(M68K_BUILD)/mac_defs.stamp \
                     | $(M68K_BUILD)
	@mkdir -p $(NODRAG)
	$(M68K_CC) $(MAC_WARN) $(M68K_FLAGS) $(MAC_DEFS) $(NODRAG_DEFS) \
	    $(MAC_INC) -c $< -o $@

NODRAG_OBJ = $(patsubst $(M68K_BUILD)/fdrop.o,$(NODRAG)/fdrop.o,\
             $(patsubst $(M68K_BUILD)/fdrop_asm.o,$(NODRAG)/fdrop_asm.o,\
             $(patsubst $(M68K_BUILD)/mm_cdev.o,$(NODRAG)/mm_cdev.o,\
             $(CDEV_OBJ))))

$(M68K_BUILD)/MacMount-nodrag.cdev: $(NODRAG_OBJ) $(CDEV_LD)
	$(M68K_LD) -T $(CDEV_LD) --defsym CDEV_BASE=0 --gc-sections \
	    $(NODRAG_OBJ) -o $(NODRAG)/cdev_at_0.elf
	$(M68K_LD) -T $(CDEV_LD) --defsym CDEV_BASE=0x40000 --gc-sections \
	    $(NODRAG_OBJ) -o $(NODRAG)/cdev_at_40000.elf
	$(M68K_OC) -O binary $(NODRAG)/cdev_at_0.elf $@
	$(M68K_OC) -O binary $(NODRAG)/cdev_at_40000.elf $(NODRAG)/moved.bin
	cmp $@ $(NODRAG)/moved.bin \
	    || (echo "FAIL: the no-drag cdev is not position-independent" \
	        >&2; exit 1)
	python3 tools/check_driver.py --code-resource $(NODRAG)/cdev_at_0.elf
	python3 tools/check_margin.py $(NODRAG)/cdev_at_0.elf \
	    --min $(CDEV_MARGIN_FLOOR)

# $$read resolves where Rez runs, so the variant's Rez runs in its own
# directory, holding its code resource under the name mac/mm_cdev.r reads
# and a copy of the driver beside it.  One .r file, two products: the
# items, the icon and the driver are the same in both, and a second copy
# of that resource file is a second thing to keep true.
#
# It used to swap the variant into build/m68k's own MacMount.cdev and put
# it back, which under make -j let the OTHER panel's Rez read the swapped
# file: MacMount.bin came out as the no-drag panel, under the dragging
# panel's name, and nothing failed.
$(M68K_BUILD)/MacMount-nodrag.bin: mac/mm_cdev.r \
                                   $(M68K_BUILD)/MacMount-nodrag.cdev \
                                   $(M68K_BUILD)/MacMount.drvr \
                                   $(M68K_BUILD)/MacMount.exmod \
                                   $(M68K_BUILD)/MacMount.capmod \
                                   $(M68K_BUILD)/MacMount.txmod \
                                   $(M68K_BUILD)/MacMount.hsmod \
                                   $(DCMOD_BINS) \
                                   $(M68K_BUILD)/MacMount.icons \
                                   $(M68K_BUILD)/mm_strings.r \
                                   mac/mm_cdev_icons.r
	cp $(M68K_BUILD)/MacMount-nodrag.cdev $(NODRAG)/MacMount.cdev
	cp $(M68K_BUILD)/MacMount.drvr $(NODRAG)/MacMount.drvr
	cp $(M68K_BUILD)/MacMount.exmod $(NODRAG)/MacMount.exmod
	cp $(M68K_BUILD)/MacMount.capmod $(NODRAG)/MacMount.capmod
	cp $(M68K_BUILD)/MacMount.txmod $(NODRAG)/MacMount.txmod
	cp $(M68K_BUILD)/MacMount.hsmod $(NODRAG)/MacMount.hsmod
	cp $(DCMOD_BINS) $(NODRAG)/
	cp $(M68K_BUILD)/MacMount.icons $(NODRAG)/MacMount.icons
	cd $(NODRAG) && $(RETRO68)/bin/Rez \
	    -I$(RETRO68)/RIncludes -I$(CURDIR)/$(M68K_BUILD) -I$(CURDIR)/mac \
	    $(CURDIR)/mac/mm_cdev.r -o $(abspath $@) -t cdev -c MMnt
	# The plain panel, and the plain name: this is the one published as
	# MacMount.bin and the one a user who reads nothing ends up with.
	python3 tools/fix_macbinary.py $@ --name "MacMount"

cdev: $(M68K_BUILD)/MacMount.bin $(M68K_BUILD)/MacMount-nodrag.bin

# THE EJECTABLE VARIANT, for the bench and not for dist/.
#
# OPEN_ITEMS.md 2.38: the drive announces diskInPlace = 2, an eject on a
# live volume takes the medium out instead of unmounting, and Prime
# answers offLinErr once it is out.  What it is FOR is one A/B at a real
# machine -- does Eject Disk go live, does the Trash stop warning, and is
# the volume ever left dimmed and offline (decision 18).
#
# It is deliberately NOT in dist/.  Decision 43 pins two published panels
# by name and sha256 in the UzTools Installer, and a third download would
# be a third thing for somebody to install by mistake.  This one is
# carried to the bench and nowhere else.
#
# A clean build rather than an incremental one: the flag changes the
# driver, the driver is carried inside the panel, and the stamp only
# guards the object it is attached to.
.PHONY: eject-variant
eject-variant:
	$(MAKE) clean-m68k
	$(MAKE) cdev DRVR_DEFS=-DMM_DRVR_EJECTABLE=1
	cp $(M68K_BUILD)/MacMount.bin $(M68K_BUILD)/MacMount-eject.bin
	python3 tools/fix_macbinary.py $(M68K_BUILD)/MacMount-eject.bin \
	    --name "MacMount ejectable"
	@echo "    $(M68K_BUILD)/MacMount-eject.bin -- decodes to 'MacMount ejectable'"
	@echo "    THIS IS A BENCH BUILD.  Do not put it in dist/."

# Mode 2: ejectable, and the eject answers without changing anything.
# Mode 1 hung at Eject Disk by creating decision 18's offline volume;
# this one never creates it.  The open question is whether the Finder
# then unmounts on its own.
.PHONY: sync-variant
# Every read on the synchronous path, for an A/B against the deferred
# completion a real SCSI driver produces (BENCH.md Session 7, BIGDISK).
sync-variant:
	$(MAKE) clean-m68k
	$(MAKE) cdev DRVR_DEFS=-DMM_DRVR_FORCE_SYNC=1
	cp $(M68K_BUILD)/MacMount-nodrag.bin $(M68K_BUILD)/MacMount-sync.bin
	python3 tools/fix_macbinary.py $(M68K_BUILD)/MacMount-sync.bin \
	    --name "MacMount sync"
	@echo "    $(M68K_BUILD)/MacMount-sync.bin -- decodes to 'MacMount sync'"
	@echo "    THIS IS A BENCH BUILD.  Do not put it in dist/."

.PHONY: trace-variant
# The deferred-completion chain, traced: per request the steps it took,
# how deep completions nested, and the host's answer when one failed.
trace-variant:
	$(MAKE) clean-m68k
	$(MAKE) cdev DRVR_DEFS=-DMM_DRVR_TRACE=1
	cp $(M68K_BUILD)/MacMount-nodrag.bin $(M68K_BUILD)/MacMount-trace.bin
	python3 tools/fix_macbinary.py $(M68K_BUILD)/MacMount-trace.bin \
	    --name "MacMount trace"
	@echo "    $(M68K_BUILD)/MacMount-trace.bin -- decodes to 'MacMount trace'"
	@echo "    THIS IS A BENCH BUILD.  Do not put it in dist/."

.PHONY: names-variant
# The panel with MacsBug names kept in its own code (mm_cdev, fdrop), for
# a crash to be read in a stack crawl on the machine.  1.1 KB bigger,
# which is exactly what it cost 6.0.8's MultiFinder at 512 KB its
# Standard File (MACOS-NOTES.md) — so a bench build.
names-variant:
	$(MAKE) clean-m68k
	mkdir -p $(M68K_BUILD)
	sed 's|/DISCARD/ : { \*(.text.\*.macsbug) }|/DISCARD/ : { *(EXCLUDE_FILE(*mm_cdev.o *fdrop.o) .text.*.macsbug) }|' \
	    mac/cdev.ld > $(M68K_BUILD)/cdev-names.ld
	grep -q EXCLUDE_FILE $(M68K_BUILD)/cdev-names.ld
	$(MAKE) cdev CDEV_LD=$(M68K_BUILD)/cdev-names.ld
	cp $(M68K_BUILD)/MacMount.bin $(M68K_BUILD)/MacMount-names.bin
	python3 tools/fix_macbinary.py $(M68K_BUILD)/MacMount-names.bin \
	    --name "MacMount names"
	@echo "    $(M68K_BUILD)/MacMount-names.bin -- decodes to 'MacMount names'"
	@echo "    THIS IS A BENCH BUILD.  Do not put it in dist/."

.PHONY: eject-variant2
eject-variant2:
	$(MAKE) clean-m68k
	$(MAKE) cdev DRVR_DEFS=-DMM_DRVR_EJECTABLE=2
	cp $(M68K_BUILD)/MacMount.bin $(M68K_BUILD)/MacMount-eject2.bin
	python3 tools/fix_macbinary.py $(M68K_BUILD)/MacMount-eject2.bin \
	    --name "MacMount eject2"
	@echo "    $(M68K_BUILD)/MacMount-eject2.bin -- decodes to 'MacMount eject2'"
	@echo "    THIS IS A BENCH BUILD.  Do not put it in dist/."

# Mode 3: Apple's image drivers' answer (OPEN_ITEMS.md 2.38).  Ejectable;
# an eject that finds the volume up keeps the disk in -- offline, it posts
# diskEvt to put it back, online it changes nothing -- and accRun takes
# the entry out once the Finder has unmounted.  Control 21/22 carry a
# "Where:" text.  A bench build, like the two above.
.PHONY: eject-variant3
eject-variant3:
	$(MAKE) clean-m68k
	$(MAKE) cdev DRVR_DEFS=-DMM_DRVR_EJECTABLE=3
	cp $(M68K_BUILD)/MacMount.bin $(M68K_BUILD)/MacMount-eject3.bin
	python3 tools/fix_macbinary.py $(M68K_BUILD)/MacMount-eject3.bin \
	    --name "MacMount eject3"
	@echo "    $(M68K_BUILD)/MacMount-eject3.bin -- decodes to 'MacMount eject3'"
	@echo "    THIS IS A BENCH BUILD.  Do not put it in dist/."

.PHONY: clean-m68k
clean-m68k:
	rm -rf $(M68K_BUILD)


# Every emulator run below is under `timeout --kill-after=10 N`, and each
# harness bounds its own processes as well (tools/guard.py).  A run that
# hits N is a failed run to diagnose, never one to retry.

# The panel, driven by the mouse on an emulated Macintosh Plus.
#
# MMProbe reports by drawing numbers on a screen with no Finder on it,
# which is the right shape for questions about the map and the wrong shape
# entirely for a control panel: what a panel is for is being clicked on,
# and what it has to produce is a volume on somebody's desktop.  So this
# boots the ordinary way, with the Finder, and works the mouse.
#
# Both systems, because the panel is the one part of MacMount the two
# systems genuinely present differently — System 6 draws the items inside
# the Control Panel's own window and System 7 gives them a window of their
# own — and one nrct rectangle has to satisfy both.
#
# System 6 runs at the 1 MB floor, with the Finder and the Control Panel
# desk accessory in memory beside the panel.  That is an ordinary
# Macintosh Plus and there is no reason to test a control panel anywhere
# else; System 7 gets 4 MB because it will not boot in less.
# macapp as well as cdev: the last step of the sequence launches MMLog,
# the companion log reader, which is one of the applications CMake builds
# rather than something the cdev carries.
maccdev: cdev macapp
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 7
	# Load and Unload, which is the pair that does not mount anything:
	# an image is taken up and put down again, and what the last frame
	# has to show is a panel all the way back to having none — Mount
	# greyed, both description lines empty.  Every other run reaches
	# that state only by closing the Control Panel.
	#
	# The read-only box is the other half of it.  Loading locks the
	# image file, unloading does NOT unlock it, and the box says so
	# both times, because the bit belongs to the file rather than to
	# the visit.
	# INSTALLING IS NOT HERE ANY MORE.  The installer is a separate
	# program in a separate repository now and its three runs moved
	# with it, along with `tools/vmac/installer.py --extfs` — which set
	# a machine up by driving MacMount's own Install button.  What
	# followed it here was one run that mounted an ISO on the disk that
	# left behind, and testing the installer's machine is the
	# installer's business.
	#
	# WHAT DID NOT GO IS THE MACHINE SETUP, and this comment used to
	# say it had.  `--extfs` is a flag on probe.py and panel.py too,
	# and there it means something else: mkboot.py --resource writes
	# Apple's three into the System Folder of the boot image directly,
	# out of vmac/extfs/, which setup.sh unpacks from Apple's CD-ROM
	# Software floppy with hfsutils.  No application is involved and it
	# predates the extraction.  So the ISO runs never depended on the
	# installer — they live in `macextfs` and they run.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --unload
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 7 --no-prime --unload
	# And the sequence decision 35 tells the user to perform, end to
	# end: load an image, which locks it; unlock it in the Finder's own
	# Get Info; come back to the panel.  What the last photograph has to
	# show is the tick GONE and the line changed to "Not locked", which
	# is the panel having re-read the bit on activation rather than kept
	# what it saw at load time.
	#
	# The Finder's Get Info is also the only place in this whole tier
	# that says MacMount locked the file WITHOUT asking MacMount.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --getinfo
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 7 --no-prime --getinfo
	# And the panel a user actually has in front of them: one cdev
	# instance, through a mount and a teardown, brought back to the
	# front at the end of it.  The runs above all reach the desktop by
	# closing the Control Panel, so what they photograph afterwards is
	# a fresh cdev that remembers nothing — the panel decision 28
	# promises, and not the one both defects in PROGRESS.md M30 lived
	# in.  Those were found on Mac OS 8.1 for want of this, and they
	# were on the Plus all along.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --reactivate
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 7 --reactivate
	# And the image FILE being let go afterwards, which the driver
	# handing its reference number back cannot say: the number is not
	# the file.  Classic Mac OS will not delete a file anything has
	# open, so the Finder deleting it is the only gesture that can tell
	# the two apart — and what it deletes is this program's own copy on
	# a volume it built two minutes earlier.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --delete-image
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 7 --delete-image
	# Writing by clicking used to run here, on both systems, and it is
	# gone rather than broken: this build does not offer a writable
	# mount at all — MM_WRITE_IMPLEMENTED in mac/mm_cdev.c — so the
	# checkbox those runs ticked is now the image file's own locked bit
	# and is never clickable.  panel.py --write refuses rather than
	# clicking a dead control and failing eight steps later.  What
	# those runs proved is in VERIFIED.md, marked as no longer offered.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --fragment
	# The same volume broken up two ways it is not broken up above, and
	# both are about the extents overflow B-tree rather than the panel.
	#
	# --deep-tree puts enough other fragmented files on the volume that
	# the tree is more than one leaf, so the capture descends through an
	# index node to find the image's runs — a branch that had run on the
	# host only, because one fragmented image gives a tree exactly one
	# leaf deep (PROGRESS.md M33).
	#
	# --too-fragmented goes past MM_MAX_EXTENTS, which is the other side
	# of the same number: what the panel has to do then is say "Image
	# file is too fragmented to mount" and stay where it is.  A short
	# volume that mounted would be decision 19's failure, so the refusal
	# is the result.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --deep-tree
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --too-fragmented \
		--no-prime --until file
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until mount \
		--image fixtures/cd_mode1_2352.bin
	# The rest of the fixtures, through the interface rather than
	# through the probe.  Two of them mount and two are refused, and
	# the refusals are as much a result as the mounts: what the panel
	# has to do with a format it cannot mount is say which one it is
	# and what the system said, by number.
	#
	# hfs_1440k is the one that had never run anywhere at all, and it
	# is the ordinary case — a 1.4 MB floppy image — rather than an
	# awkward one.  Clicking on it is what found the panel calling it
	# "1M".
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --until open \
		--image fixtures/hfs_1440k.img
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --until open \
		--image fixtures/apm_hfs.img
	# An ISO with no Foreign File Access installed: the mount is refused
	# by the system, -57, and the panel says what to install.  It is
	# also the run that photographs the LOG BOX — a refused mount is the
	# one failure the driver had a hand in, so the last few things
	# .MacMount logged go under the sentence (OPEN_ITEMS 2.7).
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until mount \
		--image fixtures/iso_basic.iso
	# MFS.  It used to stop at the mount, because the fixture was a
	# master directory block with nothing behind it and the File
	# Manager was right to refuse it.  It is a whole volume now, so it
	# goes all the way to the Finder opening it — and it primes like
	# any other floppy image.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --until open \
		--image fixtures/mfs_400k.img
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until file \
		--image fixtures/iso_longname.iso
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 7 --no-prime --until file \
		--image fixtures/iso_longname.iso
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until file \
		--image fixtures/hfs_maxname.img
	# The containers added last: a MacBinary wrapper, which primes like
	# any other because its payload is a window in the file, and a
	# 524-byte dump, which cannot be primed at all — Mini vMac takes a
	# floppy with 512-byte sectors and this has 524 — so it stops at the
	# mount rather than at the Finder's desktop-file alert.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --until open \
		--image fixtures/macbin_hfs_800k.bin
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until mount \
		--image fixtures/tag524_800k.img
	# A refusal that names the format, which is the other half of
	# handling a format: the panel says "DART: compressed, cannot be
	# mounted" where every unsupported file used to get the sentence a
	# file of noise gets.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until file \
		--image fixtures/dart_800k_lzh_junk.dart
	# Mixed-mode discs, which need the cue sheet beside the image to be
	# more than their first track.  What these three photograph is the
	# track line: a disc with audio on it says so, and a disc with no
	# sheet beside it says that rather than nothing.
	#
	# The sheet is copied under the name derived from the image's, which
	# on this volume is "A Test.img" — so the sheet's own FILE line does
	# not match, and the capture falls back on position and checks the
	# bytes.  That is the ordinary state of a downloaded disc image and
	# it is deliberately what runs here.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until file \
		--image fixtures/cd_mixed_2352.cue \
		--companion fixtures/cd_mixed_2352.bin
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until file \
		--image fixtures/cd_split_data.cue \
		--companion fixtures/cd_split_data.bin
	# The same disc without its sheet, which is the other half of the
	# decision: a lone .bin mounts as its first track and the panel
	# says the track list is unknown and what to pick to get one.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until file \
		--image fixtures/cd_mixed_2352.bin
	# And the same .bin with its sheet in the folder, which is what
	# decision 30a added: nothing is picked but the .bin, the panel
	# finds cd_mixed_2352.cue beside it by name, and the track list
	# and the volume's end come back.  --image-name is what makes this
	# a test at all — the picked file's own name is the input here, so
	# the harness may not rename it to "A Test.img".
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until file \
		--image fixtures/cd_mixed_2352.bin \
		--image-name cd_mixed_2352.bin \
		--companion fixtures/cd_mixed_2352.cue
	# A sheet whose image is not in the folder — no --companion, so it
	# is not there — refused by name, with what to do about it, rather
	# than "not a recognised disk image".
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --until file \
		--image fixtures/cd_mixed_2352.cue
	# And what that found sheet is worth once the panel has been closed
	# and opened again, which is the only sequence that tells a
	# remembered row from a re-derived one (PROGRESS.md M68).  The
	# sheet is deleted in the Finder between the two visits: the row
	# has to GO, because the file it would pick again is the sheet.  A
	# panel that had kept the image instead comes back describing the
	# whole 646K file as the volume, which is decision 19's short
	# volume arriving through a text file.
	#
	# MM_KEEP_SHEET is the control, and it is not optional: a row that
	# vanished for some other reason photographs identically, so the
	# same clicks with the sheet left alone have to bring the row back
	# — naming both files and describing the 46K track.
	MM_KEEP_SHEET=1 timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime \
		--delete-sheet \
		--image fixtures/cd_mixed_2352.bin \
		--image-name cd_mixed_2352.bin \
		--companion fixtures/cd_mixed_2352.cue
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --no-prime --delete-sheet \
		--image fixtures/cd_mixed_2352.bin \
		--image-name cd_mixed_2352.bin \
		--companion fixtures/cd_mixed_2352.cue

macprobe: macapp cdev
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 4M -o build/vmac/probe-4M.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M -o build/vmac/probe-1M.png
	# An ISO image, for the external file system hook.  The HFS runs
	# above are the control: the File Manager identifies those itself
	# and never consults the hook, which is what makes a hook call on
	# this one mean something.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --image fixtures/iso_basic.iso \
	    -o build/vmac/probe-iso-1M.png
	# The two containers whose geometry cannot be checked from the
	# outside: a wrapper that is 128 bytes of header before the volume,
	# and a sector with twelve tag bytes in front of every 512.  Both
	# would mount and be wrong if the offset were off, so what these
	# runs add is the File Manager reading a file back out of them.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M \
	    --image fixtures/macbin_hfs_800k.bin \
	    -o build/vmac/probe-macbin-1M.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --image fixtures/tag524_800k.img \
	    -o build/vmac/probe-tag524-1M.png
	# An uncompressed NDIF, which is the one container whose map is a
	# RESOURCE and the one that compiles to a map with gaps in it.
	# Three runs, because they are three different questions: the
	# wrapped file, where the fork is bytes of the data fork; the same
	# file unwrapped to two forks, where it is a fork only the File
	# Manager can open; and Apple's own Disk Copy 6.2 image with its
	# file deliberately in pieces on the host volume, which is both
	# kinds of seam at once -- a gap in the container over a run
	# boundary in the file.
	#
	# What each of them adds over the host tests is the gap edges: the
	# probe reads the block before every gap, its first block and its
	# last, derived from the map rather than sampled, because a fill
	# extent's boundaries are 512-aligned and the seam check skips them
	# (decision 24).
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --image fixtures/ndif_800k.bin \
	    -o build/vmac/probe-ndif-1M.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --unwrap \
	    --image fixtures/ndif_800k.bin \
	    -o build/vmac/probe-ndif-forks-1M.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --fragment \
	    --image fixtures/real/DiskCopy6.2.smi.bin \
	    -o build/vmac/probe-ndif-real-1M.png
	# A mixed-mode disc, with the cue sheet beside it.  What this adds is
	# the volume ending where the audio begins: the file is 742K and the
	# volume is 92 blocks, and the map has to agree with the disk over
	# every one of them.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --image fixtures/cd_mixed_2352.cue \
	    --companion fixtures/cd_mixed_2352.bin \
	    -o build/vmac/probe-mixed-1M.png
	# The deferred branch: .MMDefer between .MacMount and the disk, so
	# that a host read is still outstanding when Prime returns.  No
	# emulator's disk will do that on its own -- both complete inline --
	# so without this run the branch is never entered at all, and it is
	# the one whose failure mode is a machine that stops.  It took nine
	# commits to reach; leaving it out of the suite is how it rots.
	# Apple's own drivers do defer, on Mac OS 9 and nowhere below --
	# MACOS-NOTES, "Mac OS 9's disk drivers defer".
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --defer --mem 1M \
	    -o build/vmac/probe-defer-1M.png
	# The catalog route, TAKEN on a 68000 rather than only cross-checked
	# on one.  Mac OS 9 is the only tier whose file control blocks are
	# unreadable, so left alone this is code that composes a map and has
	# a volume read through it on a PowerPC and nowhere else -- the walk
	# is compared with the FCB array everywhere, and what the walk feeds
	# is not.  The marker file asks for it; the capture is otherwise the
	# ordinary one, so `catalog agrees` still says the two structures
	# agree about this file.
	#
	# The deep-tree Disk Copy volume because it is the richest single
	# run there is: 26 runs, an index node descended through to find
	# them, and seams inside volume blocks -- so the map the catalog
	# composed is the hardest one to compose rather than the easiest.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --catalog --deep-tree --mem 1M \
	    --image fixtures/dc42_800k.image \
	    -o build/vmac/probe-catalog-deeptree-dc42-1M.png
	$(MAKE) macprobefrag
	$(MAKE) macprobe7
	$(MAKE) macprobe75
	$(MAKE) macmfs

# The same capture on a volume whose free space is deliberately in pieces,
# so the image lands in more runs than an FCB holds and the capture has to
# walk the extents overflow B-tree to find the rest.  That is the ordinary
# case on a used machine, not the exotic one.
#
# Three shapes of seam, because they fail in different places:
#   raw HFS      runs break on 512-byte boundaries; no seam at all
#   Disk Copy    payload starts 84 bytes in, so every seam is inside a
#                512-byte volume block
#   Mode 1/2352  every seam is inside a sector's payload, give or take
#                one in 147, which is what sectorSkew describes
#
# The CD case reports PBMountVol -57.  That is noMacDskErr — the File
# Manager not recognising an ISO 9660 volume by itself, which is correct
# on a machine with nothing installed to recognise one — and not about the
# map: the block comparison above it is what says the map is right.  Give
# the machine Apple's translators and the same image mounts; that is the
# macextfs target below.
# The tier above the floor: System 7.0.1 on the SAME emulated Macintosh
# Plus, same 68000, same ROM.  Only the operating system changes, so
# anything that behaves differently is the OS and not the machine.
#
# 4 MB, because System 7 will not boot in 1 MB.  That is a fact about
# System 7 rather than a relaxation of the floor: the System 6 runs above
# still happen at 1 MB.
macprobe7: macapp
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --system 7 -o build/vmac/probe-sys7.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --system 7 --fragment \
	    --image fixtures/dc42_800k.image \
	    -o build/vmac/probe-sys7-frag-dc42.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --system 7 --unwrap \
	    --image fixtures/ndif_800k.bin \
	    -o build/vmac/probe-ndif-forks-sys7.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --system 7 --image fixtures/iso_basic.iso \
	    -o build/vmac/probe-sys7-iso.png

# And the top of what a Macintosh Plus will run.  Third System, one
# machine: 6.0.8, 7.0.1 and 7.5.3, same 68000 and same 128K ROM, so the
# axis this walks is the operating system with everything else held
# still.  Five images rather than three, because by now there are three
# file systems to cover and not one.
#
# 7.5.3 and not the 7.5.5 OPEN_ITEMS 2.5 asked for.  7.5.5 ships as an
# updater to be run on a booted machine; what tools/vmac/setup.sh pins is
# a disk that already boots, and the gap between the two is a patch
# level.  Say 7.5.3 everywhere rather than round it up.
macprobe75: macapp
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --system 7.5 -o build/vmac/probe-sys75.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --system 7.5 --fragment \
	    --image fixtures/dc42_800k.image \
	    -o build/vmac/probe-sys75-frag-dc42.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --system 7.5 --image fixtures/iso_basic.iso \
	    -o build/vmac/probe-sys75-iso.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --system 7.5 --image fixtures/mfs_400k.img \
	    -o build/vmac/probe-sys75-mfs.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --system 7.5 --extfs \
	    --image fixtures/iso_basic.iso \
	    -o build/vmac/iso-extfs-sys75.png

# Mac OS 8.1, on an emulated Quadra 650 under Basilisk II.
#
# NOT part of `macprobe`, and that is the point rather than an oversight:
# this is a different emulator with its own setup script, its own ROM and
# its own two-gigabyte system volume, and a machine that has only ever run
# tools/vmac/setup.sh has none of it.  `make macos8` says so by failing on
# a missing file rather than by timing out on a machine that never boots.
#
# What it cannot say is anything about the floor.  A Quadra is a 68040
# with an MMU, an FPU and no address error on a misaligned word, and it
# has 64 MB.  Every claim about 1 MB and about alignment still comes from
# the Plus next door.  What it CAN say is the one thing the Plus cannot:
# that the same DRVR, the same map and the same capture work two major
# versions up, with nothing selected by system or by machine.
#
# No --extfs installation step, unlike the Plus: Mac OS 8.1 ships Foreign
# File Access and both File Access modules in its own Extensions folder.
# The flag survives because MMProbe still has to be told to keep its
# measuring stub out of ToExtFS.
macos8: macapp
	timeout --kill-after=10 600 python3 tools/bii/probe.py -o build/bii/probe81.png
	timeout --kill-after=10 600 python3 tools/bii/probe.py --fragment \
	    --image fixtures/dc42_800k.image \
	    -o build/bii/probe81-frag-dc42.png
	timeout --kill-after=10 600 python3 tools/bii/probe.py --extfs --image fixtures/iso_basic.iso \
	    -o build/bii/probe81-iso.png
	timeout --kill-after=10 600 python3 tools/bii/probe.py --extfs \
	    --image fixtures/cd_mode1_2352.bin \
	    -o build/bii/probe81-cd2352.png
	# MFS, and this one is expected to FAIL with -58.  Apple took MFS
	# out of the File Manager after System 7, so a Mac OS 8.1 machine
	# has nothing that can read one; the probe says `map agrees with
	# the disk` over 62 blocks in the same photograph, which is what
	# separates "the platform dropped it" from "our map is wrong".
	#
	# --extfs is what makes that reading unambiguous: without it,
	# MMProbe's own measuring stub is in ToExtFS declining every
	# volume, and it would be the refusal rather than the system.
	timeout --kill-after=10 600 python3 tools/bii/probe.py --extfs --image fixtures/mfs_400k.img \
	    -o build/bii/probe81-mfs.png
	timeout --kill-after=10 600 python3 tools/bii/probe.py --extfs \
	    --image fixtures/cd_mixed_2352.cue \
	    --companion fixtures/cd_mixed_2352.bin \
	    -o build/bii/probe81-mixed.png
	$(MAKE) macos8panel

# And the panel, on the same Quadra, with the Finder in memory.
#
# The only tier above the Plus that can press a button.  Mac OS 9.2.2 has
# no way to place a pointer at all, so the panel is opened there and
# photographed and nothing is clicked; here the pointer is absolute, the
# same way Mini vMac's is, and the whole sequence runs.
#
# Two routes out of a mount, because they are two different callers
# asking for the same teardown (decision 33) and the driver's eject has
# to find no volume either way:
#
#   the Trash    the Finder asking — and Mac OS 8 asks the user first,
#                which neither System 6 nor System 7 does
#   Unmount      the panel asking, in application context
#
# And two file systems, because ISO 9660 needs no installation here:
# Mac OS 8.1 ships Foreign File Access itself, so a disc image mounts by
# clicking with nothing added to the System Folder.
macos8panel: cdev
	timeout --kill-after=10 2400 python3 tools/bii/panel.py
	timeout --kill-after=10 2400 python3 tools/bii/panel.py --unmount --tag=-unmount \
	    --image fixtures/iso_basic.iso
	# And an MFS image, which this system cannot read and says so.  The
	# refusal is the point: `-58` is what an ISO gets on a machine with
	# no translator as well, so the number alone does not say which
	# happened, and the sentence after it does (OPEN_ITEMS 2.9).  There
	# is nothing to click past it, so the run stops at the box.
	timeout --kill-after=10 2400 python3 tools/bii/panel.py --image fixtures/mfs_400k.img \
	    --until mounted --tag=-mfs

# Mac OS 9.2.2, on QEMU's `mac99` — a Power Macintosh G4.
#
# The only tier that is not a 68000-family Macintosh at all, and the only
# one that can settle four things:
#
#   - the panel run answers `CLAUDE.md`'s oldest open question, that a
#     period-style cdev behaves under 9.2.2's Appearance Manager — and it
#     now goes on to mount an image by being clicked;
#   - the probe run is the first time anything of MacMount's has executed
#     on a PowerPC, under Mac OS 9's own 68K emulator;
#   - it is the only system whose file control blocks cannot be read
#     (`FSFCBLen` is 4 here and 94 everywhere below), so it is the only
#     place the catalog route is TAKEN rather than merely cross-checked —
#     `extents from 1` in the probe's report, decision 37;
#   - and it is the only tier with a partitioned host disk, a host driver
#     that returns asynchronously rather than completing inline, and a
#     Mac OS Extended volume to be refused by name.
#
# NEEDS TWO TEMPLATES FIRST, once each:
#
#     python3 tools/qemu/mkdisk.py              # Mac OS Standard
#     python3 tools/qemu/mkdisk.py --extended   # Mac OS Extended
#
# Mac OS 9 will not mount a partition map built by hand — it wants
# Apple's driver partitions — so Drive Setup writes them and this fills
# copies.  The first is the disk MacMount reads; the second is the one it
# refuses by name, and it is the type Drive Setup chooses when left
# alone.  Apple's drivers are not committed and never could be; they are
# produced from the pinned install CD on the machine that runs this, the
# same way tools/vmac/setup.sh unpacks Foreign File Access.  They go in
# `qemu/` beside that CD, not in `build/`, which `make clean` empties.
#
# Not part of `macprobe` — a third emulator with its own setup script.
macos9: macapp cdev
	timeout --kill-after=10 3000 python3 tools/qemu/panel.py -o build/qemu/panel-macos9.png
	timeout --kill-after=10 1800 python3 tools/qemu/probe.py -o build/qemu/probe-macos9.png
	# The same mount with the volume arriving as a CD-ROM instead of a
	# hard disk, which needs neither a partition map nor drivers -- and
	# needs no template, so it is the one step of this target that runs
	# on a machine mkdisk.py has never been driven on.  Same report,
	# which is what says the mount is about the File Manager and the map
	# rather than about how the volume got there.
	timeout --kill-after=10 1800 python3 tools/qemu/probe.py --on-cd \
	    -o build/qemu/probe-macos9-oncd.png
	# And once more with the host's page cache kept out of the drive, so
	# that Apple's own driver has a reason to answer later rather than
	# inline.  It is the run that reaches the deferred branch reliably
	# with no shim in it -- and the one that catches the probe's own
	# asynchronous read outstanding, which is what says the completion
	# arrives from an interrupt.  Warm, that happens on some runs and
	# not others; cold, it is the ordinary case.  MACOS-NOTES,
	# "Mac OS 9's disk drivers defer".
	timeout --kill-after=10 1800 python3 tools/qemu/probe.py --on-cd --cold \
	    -o build/qemu/probe-macos9-cold.png
	# ISO 9660, through the Foreign File Access Mac OS 9 ships itself --
	# no installation step, as on the Quadra.  --extfs keeps MMProbe's
	# own measuring stub out of ToExtFS, which would otherwise be the
	# thing declining the volume.
	timeout --kill-after=10 1800 python3 tools/qemu/probe.py --extfs --image fixtures/iso_basic.iso \
	    -o build/qemu/probe-macos9-iso.png
	# And the one disk MacMount will not read an image off, which is the
	# one Drive Setup makes when nobody stops it: Mac OS Extended.  The
	# Finder copies the image onto it, because nothing on Linux writes
	# HFS+, and the panel then says so by name.  NEEDS
	# `python3 tools/qemu/mkdisk.py --extended` first, once, beside the
	# HFS template.
	timeout --kill-after=10 3000 python3 tools/qemu/panel.py --host-disk \
	    --keep-host-disk qemu/host-extended.dsk \
	    -o build/qemu/panel-macos9-extended.png
	# And the probe against that disk, which is the two-way check on a
	# host file system it had never seen: the panel's mount says the map
	# is right as far as the volume it presents, and this reads every
	# sampled block through the File Manager and through the disk driver
	# and compares them.  It uses the disk the step above just kept,
	# because nothing on Linux writes HFS+.
	timeout --kill-after=10 1800 python3 tools/qemu/probe.py --host-extended \
	    -o build/qemu/probe-macos9-extended.png
	# The same, on the volume M45 had the Finder tear holes in, where
	# the image needs more runs than a catalog record's eight
	# descriptors hold and the rest come out of the HFS+ extents
	# overflow tree.  That walk is checked on the host by
	# tests/unit_hfsplus_real.c; this is it composing a map and being
	# read through, on the machine.  --fragment-host is what makes the
	# disk, once.
	timeout --kill-after=10 1800 python3 tools/qemu/probe.py --host-extended qemu/host-extended-frag.dsk \
	    -o build/qemu/probe-macos9-extended-frag.png
	# And out again, both ways, because they are two callers asking for
	# the same teardown (decision 33) and the driver's eject has to find
	# no volume either way.  The button is the panel asking, in
	# application context; the Trash is the Finder asking.
	timeout --kill-after=10 3000 python3 tools/qemu/panel.py --unmount \
	    -o build/qemu/panel-macos9-unmount.png
	timeout --kill-after=10 3000 python3 tools/qemu/panel.py --put-away \
	    -o build/qemu/panel-macos9-putaway.png

# The files nobody here wrote, in front of the panel, on the floor target.
#
# Every other panel run points MacMount at a fixture make_fixtures.py
# built, which proves the panel agrees with this repository's idea of a
# format.  These three were written by other people's software and are
# fetched by SHA-256 rather than committed, so this target is separate:
# a machine without them cannot run it.
#
#     python3 tools/get_real_samples.py
#
# Two mount and three are refused by name, which is the pair of answers
# worth having from a real file.  The MacBinary one is --no-prime and it
# matters: the 800K floppy inside it came with its own Desktop file in
# 1995, so nothing here touches a byte of it.
macreal: cdev macapp
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --mem 1M --no-prime \
	    --image fixtures/real/Lineshare3.2.image.bin --until open
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --mem 1M --no-prime \
	    --image fixtures/real/SerialNumbersV2.0.sit.bin --until file
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --mem 1M --no-prime \
	    --image fixtures/real/RealZoomosx12.dmg --until file
	# And a Boston Computer Society disk from the middle eighties: a real
	# Disk Copy 4.2 file, tags and all, around a real MFS volume.  Both
	# of those had only ever been checked against fixtures this
	# repository writes — and nothing on Linux writes MFS at all, so
	# until this file there was no other kind of MFS to have
	# (OPEN_ITEMS 2.9).  --no-prime, like the MacBinary one: the disk
	# came with its own DeskTop file in about 1986.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --mem 1M --no-prime \
	    --image fixtures/real/BCSUtilities3.image --until open
	# And the one this project went looking for: a real DART archive,
	# an 800K program disk somebody compressed with Apple's own tool in
	# 1990.  DART is the format a user of these machines is most likely
	# to be holding, and until this file the panel had only ever said
	# its name over four bytes make_fixtures.py writes.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --mem 1M --no-prime \
	    --image fixtures/real/Studio8_Program.dart --until file
	# And a REAL Mode 2 Form 1 / XA disc, which this project could not
	# make and had to go and find: BigDisk, Syncronys Softcorp, 1997.
	# Every other XA fixture here is one ISO this repository wrapped
	# four ways.  What a pressed disc adds is the part that is not in the
	# standard — what a plant puts in the sixteen sectors of system area,
	# which is where the first version of this rule went wrong.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --mem 1M \
	    --image fixtures/real/bigdisk_xa.bin \
	    -o build/vmac/xa-real-extfs-sys6-1M.png
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 6 --image fixtures/real/bigdisk_xa.bin

# MFS, which is in ROM beside HFS and needed no code of ours at all.
#
# Three steps, and the first is the one worth explaining.  The fixture is
# handed to the machine as an ordinary floppy with nothing of MacMount's
# involved, so that the ROM's own File Manager says whether it is an MFS
# volume before the driver is ever pointed at it.  Nothing on Linux writes
# MFS, so tools/make_fixtures.py builds it from the format as documented —
# and a fixture checked only by the parser in this tree proves that two
# pieces of our own code agree with each other.  That has been wrong three
# times, and each time it produced a volume that mounted and looked like a
# working volume.  OPEN_ITEMS 2.9.
#
# The panel run for the same image is in maccdev with the other clicking.
macmfs: macapp cdev
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --system 6 --as-floppy \
	    --image fixtures/mfs_400k.img
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --image fixtures/mfs_400k.img \
	    -o build/vmac/probe-mfs-1M.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --system 7 --image fixtures/mfs_400k.img \
	    -o build/vmac/probe-sys7-mfs.png

macprobefrag: macapp cdev
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --fragment \
	    -o build/vmac/probe-frag-1M.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --fragment \
	    --image fixtures/dc42_800k.image \
	    -o build/vmac/probe-frag-dc42-1M.png
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --fragment \
	    --image fixtures/cd_mode1_2352.bin \
	    -o build/vmac/probe-frag-cd-1M.png
	# And one out of a two-level extents tree, which the three above
	# cannot be: one fragmented image puts two records in that tree and
	# a leaf node holds twenty-two, so the descent through an index node
	# never runs on a volume with a single image on it.  --deep-tree
	# fills the leaf with filler written for the purpose.  The Disk Copy
	# image because it is the richest of the three — its seams fall
	# inside volume blocks — so one run covers the descent and the seams
	# together (PROGRESS.md M33).
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --mem 1M --deep-tree \
	    --image fixtures/dc42_800k.image \
	    -o build/vmac/probe-deeptree-dc42-1M.png

# ISO 9660, with the file system that mounts it.
#
# Everything else here runs on a stock system with nothing installed.
# This one installs Apple's Foreign File Access and its two File Access
# modules, which is what an ISO 9660 volume needs to be claimed by
# anything at all, and is the only tier where an ISO image becomes a
# volume rather than an error number.  tools/vmac/setup.sh fetches them.
#
# Both halves matter and they answer different questions.  The probe says
# the map is right and the File Manager can read through it; the panel
# says somebody can do it by clicking, with a Finder in memory at the
# 1 MB floor.
macextfs: macapp cdev
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --mem 1M \
	    --image fixtures/iso_basic.iso \
	    -o build/vmac/iso-extfs-sys6-1M.png
	# The one that needs every part of the machinery at once: five runs
	# out of the extents overflow B-tree, seams inside a sector's
	# payload, sync and ECC stripped per sector, and an ISO 9660 file
	# system on top of all of it.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --mem 1M --fragment \
	    --image fixtures/cd_mode1_2352.bin \
	    -o build/vmac/iso-extfs-sys6-1M-cd2352-frag.png
	# 2352 plus 96 bytes of subchannel.  Its first sector is byte for
	# byte the 2352-byte track's, so nothing but where the second sync
	# pattern falls distinguishes them, and a wrong answer is a volume
	# whose sectors drift 96 bytes each.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --mem 1M \
	    --image fixtures/cd_mode1_2448.bin \
	    -o build/vmac/iso-extfs-sys6-1M-cd2448.png
	# Mode 2 Form 1 / XA: the same 2048-byte logical block, eight bytes
	# further into the sector, past a subheader.  The whole difference
	# from the Mode 1 run above is one dataOffset, which is exactly why
	# it has to mount and be READ here rather than be checked on the
	# host: eight bytes of skew composes a map that looks right, agrees
	# with the disk block for block, and hands the translator rubbish.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --mem 1M \
	    --image fixtures/cd_mode2_2352.bin \
	    -o build/vmac/iso-extfs-sys6-1M-mode2.png
	# The same track through a sheet, because MODE2/2352 is now a track
	# the cue path CHOOSES rather than one it names and refuses.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --mem 1M \
	    --image fixtures/cd_mode2_2352.cue \
	    --companion fixtures/cd_mode2_2352.bin \
	    -o build/vmac/iso-extfs-sys6-1M-mode2cue.png
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 6 --image fixtures/cd_mode2_2352.bin
	# The layout a PRESSING PLANT writes, which is not the one a fixture
	# generator guesses: an empty FORM 2 system area in front of Form 1
	# descriptors, measured off a real Philips Video CD.  The rule that
	# reads the form off the first sector that says anything refuses this
	# disc at sector 0, and the disc mounts.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --mem 1M \
	    --image fixtures/cd_mode2xa_2352.bin \
	    -o build/vmac/iso-extfs-sys6-1M-mode2xa.png
	# And the two Mode 2 sectors that are NOT Form 1, refused by name in
	# front of a Finder.  Built from the same ISO as the one above, so
	# the only thing separating three outcomes is eight bytes at offset
	# 16 — and what the machine adds is that each sentence fits the
	# dialog it has to fit in.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 6 --image fixtures/cd_mode2form2_2352.bin
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 6 --image fixtures/cd_mode2plain_2352.bin
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --system 7 \
	    --image fixtures/iso_basic.iso \
	    -o build/vmac/iso-extfs-sys7.png
	# High Sierra, the format ISO 9660 was standardised from and the one
	# Apple's third translator is for — installed beside the other two in
	# every run above and, until this fixture, with nothing ever put in
	# front of it.
	#
	# The blocks this one asks for are the interesting part of the
	# output: the probe prints them, and they are what showed that the
	# translator was reading the path table and stopping there when the
	# fixture had the record layout wrong.  MACOS-NOTES.md has it.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --mem 1M \
	    --image fixtures/hs_basic.iso \
	    -o build/vmac/hs-extfs-sys6-1M.png
	# --no-prime: priming hands the image to the emulator as a writable
	# floppy so a System 6 Finder can put a Desktop file on it, and Mini
	# vMac takes 800K and 1.4M raw floppies and nothing else.  An ISO
	# 9660 volume is read-only anyway and its translator does not want
	# one.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 6 --image fixtures/iso_basic.iso
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 6 --image fixtures/cd_mode1_2352.bin
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 7 --image fixtures/iso_basic.iso
	# The soundtrack disc: forty tracks, and a sheet of six and a half
	# kilobytes because every track carries a title.  Three times the
	# buffer it is read through, which is the point — until the sheet
	# was parsed a chunk at a time this file was not recognised as a cue
	# sheet at all, and what a disc could say about itself was bounded
	# by a buffer rather than by the disc.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --mem 1M \
	    --image fixtures/cd_manytracks.cue \
	    --companion fixtures/cd_manytracks_data.bin \
	    -o build/vmac/manytracks-extfs-sys6-1M.png
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 6 --image fixtures/cd_manytracks.cue \
	    --companion fixtures/cd_manytracks_data.bin
	# The same High Sierra image with a Finder in memory: the panel says
	# "High Sierra, 46K" and "Mounted read-only on drive 7", and the
	# Finder opens the volume and lists what is in it.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 6 --image fixtures/hs_basic.iso
	# The disc whose data track is not at the start of the file: a
	# hundred and fifty sectors of pregap and a second of music in front
	# of it, and nothing but the cue sheet says so.  Without the sheet
	# this file is not recognised at all — there is no sync pattern at
	# byte 0 — so it is the one that says the cue path works rather than
	# merely runs.
	timeout --kill-after=10 600 python3 tools/vmac/probe.py --extfs --mem 1M \
	    --image fixtures/cd_audiofirst_2352.cue \
	    --companion fixtures/cd_audiofirst_2352.bin \
	    -o build/vmac/iso-extfs-sys6-1M-audiofirst.png
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 6 --image fixtures/cd_audiofirst_2352.cue \
	    --companion fixtures/cd_audiofirst_2352.bin
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 7 --image fixtures/cd_mixed_2352.cue \
	    --companion fixtures/cd_mixed_2352.bin
	# The sheet found rather than picked — decision 30a.  Nothing is
	# chosen but the .bin, and the volume still ends where the audio
	# begins: 46K mounted, not the 646K the file holds.  --image-name
	# is what makes it a test, since the picked file's own name is the
	# input and the harness would otherwise rename it.
	timeout --kill-after=10 3600 python3 tools/vmac/panel.py --extfs --no-prime --until open \
	    --system 6 --image fixtures/cd_mixed_2352.bin \
	    --image-name cd_mixed_2352.bin \
	    --companion fixtures/cd_mixed_2352.cue

check: test m68ktest m68k

clean:
	rm -rf $(BUILD)

.PHONY: all test fixtures m68k m68ktest cdev macapp macprobe \
	macprobe75 macos8 macos8panel macos9 \
        macprobefrag macprobe7 macextfs maccdev check clean
