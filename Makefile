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
CORE_OBJ = $(patsubst src/%.c,$(BUILD)/%.o,$(CORE_SRC))
CORE_HDR = include/macmount.h $(wildcard src/*.h)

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
M68K_FLAGS = -Os -mpcrel -fno-common -ffreestanding -ffunction-sections \
             -fdata-sections -fomit-frame-pointer -DMM_NO_LIBC=1
M68K_BUILD = $(BUILD)/m68k

DRVR_SRC = driver/mm_drvr.c
DRVR_OBJ = $(M68K_BUILD)/mm_drvr.o $(M68K_BUILD)/mm_drvr_header.o \
           $(patsubst src/%.c,$(M68K_BUILD)/%.o,$(CORE_SRC))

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

$(M68KL_BUILD)/unit_tests: $(TEST_SRC) $(CORE_SRC) $(CORE_HDR) tests/mm_test.h \
                           | $(M68KL_BUILD)
	$(M68KL_CC) $(WARN) -O2 -g -static $(INC) -Itests \
	    $(TEST_SRC) $(CORE_SRC) -o $@

m68ktest: $(M68KL_BUILD)/unit_tests
	$(QEMU_M68K) $(M68KL_BUILD)/unit_tests fixtures

# ---------------------------------------------------------------- m68k

$(M68K_BUILD)/%.o: src/%.c $(CORE_HDR) | $(M68K_BUILD)
	$(M68K_CC) $(M68K_WARN) $(M68K_FLAGS) $(INC) -c $< -o $@

$(M68K_BUILD)/mm_drvr.o: driver/mm_drvr.c driver/mm_drvr.h $(CORE_HDR) \
                         | $(M68K_BUILD)
	$(M68K_CC) $(M68K_WARN) $(M68K_FLAGS) $(INC) -Idriver -c $< -o $@

$(M68K_BUILD)/mm_drvr_header.o: driver/mm_drvr_header.S | $(M68K_BUILD)
	$(M68K_CC) -c $< -o $@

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
CORE_M68K_OBJ = $(patsubst src/%.c,$(M68K_BUILD)/%.o,$(CORE_SRC))

$(M68K_BUILD)/core_complete.elf: $(CORE_M68K_OBJ) driver/drvr.ld
	$(M68K_LD) -T driver/drvr.ld --defsym DRVR_BASE=0 \
	    --entry=mm_detect $(CORE_M68K_OBJ) -o $@

m68k: $(M68K_BUILD)/MacMount.drvr $(M68K_BUILD)/core_complete.elf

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
	rm -f build-mac/mm_driver.r.rsrc.bin build-mac/MMProbe.bin
	$(MAKE) -C build-mac

# What the host tests cannot answer: where the image file physically is.
# MMProbe reads the same block through the File Manager and through the
# disk's driver at the composed device offset, and compares.
macprobe: macapp
	python3 tools/vmac/probe.py --mem 4M -o build/vmac/probe-4M.png
	python3 tools/vmac/probe.py --mem 1M -o build/vmac/probe-1M.png
	# An ISO image, for the external file system hook.  The HFS runs
	# above are the control: the File Manager identifies those itself
	# and never consults the hook, which is what makes a hook call on
	# this one mean something.
	python3 tools/vmac/probe.py --mem 1M --image fixtures/iso_basic.iso \
	    -o build/vmac/probe-iso-1M.png
	$(MAKE) macprobefrag
	$(MAKE) macprobe7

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
# Manager not recognising an ISO 9660 volume, which is correct — and not
# about the map: the 42-block comparison above it is what says the map is
# right.  See OPEN_ITEMS 2.3.
# The tier above the floor: System 7.0.1 on the SAME emulated Macintosh
# Plus, same 68000, same ROM.  Only the operating system changes, so
# anything that behaves differently is the OS and not the machine.
#
# 4 MB, because System 7 will not boot in 1 MB.  That is a fact about
# System 7 rather than a relaxation of the floor: the System 6 runs above
# still happen at 1 MB.
macprobe7: macapp
	python3 tools/vmac/probe.py --system 7 -o build/vmac/probe-sys7.png
	python3 tools/vmac/probe.py --system 7 --fragment \
	    --image fixtures/dc42_800k.image \
	    -o build/vmac/probe-sys7-frag-dc42.png
	python3 tools/vmac/probe.py --system 7 --image fixtures/iso_basic.iso \
	    -o build/vmac/probe-sys7-iso.png

macprobefrag: macapp
	python3 tools/vmac/probe.py --mem 1M --fragment \
	    -o build/vmac/probe-frag-1M.png
	python3 tools/vmac/probe.py --mem 1M --fragment \
	    --image fixtures/dc42_800k.image \
	    -o build/vmac/probe-frag-dc42-1M.png
	python3 tools/vmac/probe.py --mem 1M --fragment \
	    --image fixtures/cd_mode1_2352.bin \
	    -o build/vmac/probe-frag-cd-1M.png

check: test m68ktest m68k

clean:
	rm -rf $(BUILD)

.PHONY: all test fixtures m68k m68ktest macapp macprobe macprobefrag \
        macprobe7 check clean
