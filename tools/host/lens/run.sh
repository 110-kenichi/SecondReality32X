#!/bin/bash
# LNS&ZOOM (part 9): sh/part_lens.c against the original's model (reads
# LENS.EX4 from the original's sources); jitter 0 / 1, "split".
. "$(dirname "$0")/../common.sh"
part part_lens.c
cc_h harness.c -o "$W/harness" || exit 1
EX4=$REF/LENS/LENS.EX4
"$W/harness" "$(rom 9)" "$EX4" 0
"$W/harness" "$(rom 9)" "$EX4" 1
"$W/harness" "$(rom 9)" "$EX4" 1 split
