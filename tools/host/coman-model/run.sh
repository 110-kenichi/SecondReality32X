#!/bin/bash
# 3DSINFLD models (no ROM): model.c the original (or "cpp": the C++
# version) frame by frame; fast.c the column order of case B; sim.c and
# csim.c cache simulations of the layouts tried (HANDOFF 3DSINFLD).
. "$(dirname "$0")/../common.sh"
prep w12
for p in model fast sim csim; do gcc -O2 -w -I. $p.c -o "$W/$p" || exit 1; done
cd "$W" && ./model "" "" 100 | tail -3 && ./model cpp "" 100 | tail -3
