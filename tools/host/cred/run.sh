#!/bin/bash
# CRED (part 19): sh/part_cred.c against the original's model (the
# picture and the 32-row font); "x": the other check of harness.c main.
. "$(dirname "$0")/../common.sh"
part part_cred.c
prep font32
cc_h harness.c -o "$W/harness" || exit 1
"$W/harness" "$(rom 19)" "$W/font32.bin"
"$W/harness" "$(rom 19)" "$W/font32.bin" x
