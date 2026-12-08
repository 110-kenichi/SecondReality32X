#!/bin/bash
# PLZPART (part 10): sh/part_plz.c against a model of the original; "split":
# random master / slave split. KUVA_MAX=1 prints the texture use (kuva).
. "$(dirname "$0")/../common.sh"
part part_plz.c
cc_h harness.c -o "$W/harness" || exit 1
"$W/harness" "$(rom 10)"
"$W/harness" "$(rom 10)" split
