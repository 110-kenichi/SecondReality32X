#!/bin/bash
# ALKU (part 0): sh/part_alku.c against a model of the original. 0 / 1:
# the step mode of the harness (harness.c main).
. "$(dirname "$0")/../common.sh"
part part_alku.c
cc_h -O1 harness.c -o "$W/harness" || exit 1
"$W/harness" "$(rom 0)" 0 && "$W/harness" "$(rom 0)" 1
