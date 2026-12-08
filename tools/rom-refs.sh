#!/bin/bash
# Code that runs from SDRAM (RAMCODE, 0x06......) but refers to ROM
# (0x02......): libgcc helpers (__sdivsi3, __ashlsi3_r0, __ashiftrt_r4_n,
# ...), functions and tables left in ROM. A ROM cache line costs about
# 1.3 FRT counts a byte (sh/hw.h), so these do not belong in a loop.
#   tools/rom-refs.sh [build/sr32x.elf]     (in WSL, from the repository)
# Prints: count, the SDRAM function, the ROM symbol it refers to.
ELF=${1:-build/sr32x.elf}
B=/opt/toolchains/mars/sh-elf/bin
$B/sh-elf-objdump -d "$ELF" |
    awk '/^060[0-3][0-9a-f]+ <.*>:/ { f = $2 }
         /^0[0-57-9][0-9a-f]+ <.*>:/ { f = "" }
         /! 2[0-9a-f]{6} </ { if (f != "") print f, $NF }' |
    sort | uniq -c | sort -k2
