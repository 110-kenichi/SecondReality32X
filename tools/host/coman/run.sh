#!/bin/bash
# 3DSINFLD (part 13): sh/part_coman.c (C path of coman_run) against the
# original's model; "split": random master / slave split.
. "$(dirname "$0")/../common.sh"
part part_coman.c
prep w12
cc_h harness.c -o "$W/harness" || exit 1
ROMF=$(rom 13)
cd "$W" && ./harness "$ROMF" && ./harness "$ROMF" split
