# Sourced by the run.sh scripts (WSL / Linux, gcc, python3).
#   R    repository root          W    work dir (git-ignored)
#   REF  the original's sources (only lens uses them):
#        $SR_REF, else D:\OpenCode\SecondReality-A1200\reference\SecondReality
#   rom N   the ROM a harness reads (data, tables): $ROM, else build/pN
cd "$(dirname "$0")"
R=$(cd ../../.. && pwd)
W=$PWD/work
mkdir -p "$W"
REF=${SR_REF:-/mnt/d/OpenCode/SecondReality-A1200/reference/SecondReality}
# copy a source of sh/ into work/, so that its #include "demo.h" etc. find
# the stubs here (-I.) and not sh/'s headers
part() { cp "$R/sh/$1" "$W/${2:-$1}"; }
rom() {
    local f=${ROM:-$R/build/p$1/sr32x.32x}
    [ -f "$f" ] || { echo "no ROM $f: make B=build/p$1 DEFS=-DSTART_PART=$1" >&2; exit 1; }
    echo "$f"
}
prep() { python3 "$R/tools/host/prep.py" "$W" "$@"; }
cc_h() { gcc -O2 -w -I. -I"$W" "$@"; }
