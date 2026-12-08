# SecondReality32X build (marsdev toolchain, run in WSL).
#   make            build build/sr32x.32x
#   make -j8        parallel build is safe: every generated input is a target
#   make B=build/band DEFS="-DDEF_MODE=0 -DDEF_PROFILE=1"   other start-up split
#                   (DEFS is not tracked: use a separate B or make clean)
#   make clean

MARSDEV ?= /opt/toolchains/mars
MDBIN    = $(MARSDEV)/m68k-elf/bin
SHBIN    = $(MARSDEV)/sh-elf/bin

MDCC   = $(MDBIN)/m68k-elf-gcc
MDOBJC = $(MDBIN)/m68k-elf-objcopy
SHCC   = $(SHBIN)/sh-elf-gcc
SHAS   = $(SHBIN)/sh-elf-as
SHOBJC = $(SHBIN)/sh-elf-objcopy
PYTHON ?= python3

B      ?= build
TARGET  = $(B)/sr32x.32x

MDCFLAGS  = -m68000 -O2 -Icommon -fomit-frame-pointer -Wall -Wextra -std=c99 -ffreestanding -MMD -MP $(DEFS)
MDASFLAGS = -x assembler-with-cpp -Imd -m68000 -Wa,--register-prefix-optional
MDLDFLAGS = -T md/md.ld -nostdlib -Wl,--no-warn-rwx-segments

SHCFLAGS  = -m2 -mb -O2 -Icommon -fomit-frame-pointer -Wall -Wextra -std=c99 -ffreestanding -MMD -MP $(DEFS)
SHASFLAGS = --small -I$(B)
# --no-check-sections: sh/sh.ld .u2_ovl runs inside part_work (.bss)
SHLDFLAGS = -T sh/sh.ld -nostdlib -Wl,--no-warn-rwx-segments -Wl,--no-check-sections
SHLIBS    = -lgcc

# 68000: start.o first (security code at ROM 0x3F0 via .text.keepboot)
MDOBJS = $(B)/md/start.o $(patsubst md/%.c,$(B)/md/%.o,$(wildcard md/*.c))
# SH2: start.o first (ROM header at offset 0, vector tables first in .data)
SHOBJS = $(B)/sh/start.o $(patsubst sh/%.c,$(B)/sh/%.o,$(wildcard sh/*.c)) $(patsubst sh/%.S,$(B)/sh/%.o,$(wildcard sh/*.S))

.PHONY: all clean
all: $(TARGET)

$(B)/md $(B)/sh:
	mkdir -p $@

# ---- 68000 ----
$(B)/md/%.o: md/%.s | $(B)/md
	$(MDCC) $(MDASFLAGS) -c $< -o $@

$(B)/md/%.o: md/%.c | $(B)/md
	$(MDCC) $(MDCFLAGS) -c $< -o $@

$(B)/md_start.elf: $(MDOBJS) md/md.ld
	$(MDCC) $(MDLDFLAGS) $(MDOBJS) -o $@ -lgcc

$(B)/md_start.bin: $(B)/md_start.elf
	$(MDOBJC) -O binary $< $@

# ---- SH2 ----
# sh/start.s does .incbin "md_start.bin" (searched in -I$(B)): explicit dependency
$(B)/sh/start.o: sh/start.s $(B)/md_start.bin | $(B)/sh
	$(SHAS) $(SHASFLAGS) $< -o $@

$(B)/sh/%.o: sh/%.c | $(B)/sh
	$(SHCC) $(SHCFLAGS) -c $< -o $@

# hand-written SH-2 code (sh/*.S, through the C preprocessor)
$(B)/sh/%.o: sh/%.S | $(B)/sh
	$(SHCC) -m2 -mb $(DEFS) -c $< -o $@

$(B)/sr32x.elf: $(SHOBJS) sh/sh.ld
	$(SHCC) $(SHLDFLAGS) $(SHOBJS) -o $@ $(SHLIBS)

$(B)/sr32x.bin: $(B)/sr32x.elf
	$(SHOBJC) -O binary $< $@

# ---- ROM data area (common/sound_ipc.h DATA_BASE) ----
$(B)/data.bin: tools/make_data.py tools/s3m_convert.py tools/readp.py assets/music/MUSIC0.S3M assets/music/MUSIC1.S3M $(wildcard assets/images/* assets/endscrl/* assets/dots/* assets/tunneli/* assets/forest/* assets/water/* assets/pam/* assets/alku/* assets/lens/* assets/plz/* assets/coman/* assets/jplogo/* assets/credits/* assets/techno/* assets/glenz/* assets/u2a/* assets/u2e/* assets/visu/*)
	$(PYTHON) tools/make_data.py $@ $(B)/datawork

$(TARGET): $(B)/sr32x.bin $(B)/data.bin tools/fixrom.py
	$(PYTHON) tools/fixrom.py $(B)/sr32x.bin $(B)/data.bin $@

clean:
	rm -rf $(B)

-include $(wildcard $(B)/md/*.d $(B)/sh/*.d)
