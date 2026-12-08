#!/bin/bash
# RAYSCRL (part 12): sh/part_rayscrl.c + sh/split.c against the
# original's putrouts1 (WAT1..3.DAT on BKG.CLX, MIEKKA.SCI), random 1 / 2
# VBlank steps and random master / slave splits; prints "ok=1" when every
# frame matches ("scr" = moves compared). Argument: the split's max
# (wl[].max).
. "$(dirname "$0")/../common.sh"
# the reference hook: scr() calls ref_hook() (hr.c) before each move
sed 's/^static void scr(void)$/static void scr_impl(void);\nstatic void ref_hook(void);\nstatic void scr(void) { ref_hook(); scr_impl(); }\nstatic void scr_impl(void)/' \
    "$R/sh/part_rayscrl.c" > "$W/ray.c"
grep -q scr_impl "$W/ray.c" || { echo "sh/part_rayscrl.c: no static void scr(void)" >&2; exit 1; }
part split.c
for f in BKG.CLX MIEKKA.SCI WAT1.DAT WAT2.DAT WAT3.DAT; do cp "$R/assets/water/$f" "$W/"; done
gcc -O2 -w -Istub -I"$W" hr.c -o "$W/hr" || exit 1
cd "$W" && ./hr "$@"
