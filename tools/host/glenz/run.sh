#!/bin/bash
# GLENZ: the original's model (orig.h) alone: stats.c the largest change
# per frame, chk16.c the 16-bit ranges of the bounce (yposa * boingm),
# b16.c a 16-bit check.
. "$(dirname "$0")/../common.sh"
for p in stats chk16 b16; do gcc -O2 -w -I. -DREF="\"$REF/GLENZ/\"" $p.c -o "$W/$p" || exit 1; done
for p in stats chk16 b16; do echo "== $p"; "$W/$p" | tail -3; done
