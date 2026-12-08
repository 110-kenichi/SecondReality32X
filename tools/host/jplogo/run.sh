#!/bin/bash
# JPLOGO (part 14): sh/part_jplogo.c against the original's model; "split".
. "$(dirname "$0")/../common.sh"
part part_jplogo.c
cc_h harness.c -o "$W/harness" || exit 1
"$W/harness" "$(rom 14)"
"$W/harness" "$(rom 14)" split
