#!/bin/sh
# Checks on a linked jasp.db, run inside the build image by "./build.sh check".
#
# 1. No soft-float code: __mulsf3 and friends must not be linked in (see the
#    Makefile on -m68881).
# 2. The float math functions in the executable. Those of amiga_libfix.o
#    replace libnix's (see there); any other comes from libnix's libm. With
#    -m68040 -m68881 the linker takes libm020/libm881/libm.a, whose functions
#    return in fp0 as the callers expect (checked for truncf, the one the game
#    module uses beyond amiga_libfix.c's); the plain libm.a's return in d0.
# 3. The modules' entry points and markers exist under their prefixed names.

DB=${1:-objects/jasp.db}
OBJDIR=${2:-objects}
NM=m68k-amigaos-nm

echo "soft-float helpers (must be 0): $($NM $DB | grep -c '__mulsf3\|__addsf3\|__divsf3\|__muldf3\|__adddf3\|__divdf3')"

echo "float math functions linked in:"
$NM $DB | awk '$2 ~ /^[Tt]$/ { print $3 }' | grep -E '^_(sqrt|sin|cos|tan|asin|acos|atan|atan2|floor|ceil|rint|fabs|fmod|pow|exp|log|log10|round|trunc|nearbyint|lrint|lround|hypot|fmin|fmax|copysign|ldexp|frexp|modf|scalbn|cbrt|exp2|log2|sinh|cosh|tanh|fdim|fma|remainder)f$' | sort | tr '\n' ' '
echo
echo "of those, defined by amiga_libfix.o:"
$NM $OBJDIR/os/code/amigaos/amiga_libfix.o | awk '$2 == "T" { print $3 }' | grep 'f$' | sort | tr '\n' ' '
echo

echo "module symbols:"
$NM $DB | grep -E ' _(game_GetGameAPI|game_vmMain|game_dllEntry|rd_GetRefAPI|game_mod_(data|bss)_(begin|end)|rd_mod_(data|bss)_(begin|end))$'
