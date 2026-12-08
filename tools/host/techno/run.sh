#!/bin/bash
# TECHNO (part 6): sh/part_techno.c against a model of the original on an
# emulated VGA. Arguments go to the harness: v=N (TECHNO_VARS variant),
# split, tick1. All variants: ./run.sh all
. "$(dirname "$0")/../common.sh"
part part_techno.c
prep sin circle
cc_h -DTECHNO_VARS harness.c -o "$W/harness" || exit 1
ROMF=$(rom 6)
cd "$W"
if [ "$1" = all ]; then
    for v in 0 1 2 4 7; do
        echo "v=$v"; ./harness "$ROMF" v=$v 2>&1 | tail -3
        echo "v=$v split"; ./harness "$ROMF" v=$v split 2>&1 | tail -3
    done
else
    ./harness "$ROMF" "$@"
fi
