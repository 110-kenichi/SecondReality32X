#!/bin/bash
# U2 (visu.c polygon fill): the old section code (oldsec.c) and the new
# one (newsec.c) draw the same random polygons for 3000 frames; the
# pictures must be the same. Snapshots, not sh/visu.c itself.
. "$(dirname "$0")/../common.sh"
D=-DAFILLDIV="\"$R/assets/visu/AFILLDIV.INC\""
gcc -O2 -w -I. "$D" -o "$W/ref" ref.c -lm && gcc -O2 -w -I. "$D" -o "$W/new" new.c -lm || exit 1
"$W/ref" 3000 "$W/ref.bin" && "$W/new" 3000 "$W/new.bin" && cmp "$W/ref.bin" "$W/new.bin" && echo SAME
rm -f "$W/ref.bin" "$W/new.bin"     # 192 MB each
