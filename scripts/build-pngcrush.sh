#!/bin/bash
# pngcrush 1.8.10 with its bundled libpng 1.6.26 and zlib (LIBPNG_UNIFIED) for one ABI:
# build/<abi>-<arch>/bin/pngcrush
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
S=$R/work/pngcrush
O=$B/obj/pngcrush; mkdir -p "$O"
DEF=(-DLIBPNG_UNIFIED -DNO_GZ -I"$S")
# The bundled libpng would use its ARM NEON filters, which are not compiled in.
[ "$IO_ABI" = raspi ] && DEF+=(-DPNG_ARM_NEON_OPT=0)
objs=()
for f in pngcrush adler32 compress crc32 deflate infback inffast inflate inftrees trees uncompr zutil; do
  extra=(); [ $f = deflate ] && extra=(-DTOO_FAR=32767)
  "$CC" "${CFLAGS[@]}" -std=gnu90 -O3 -funroll-loops "${DEF[@]}" ${extra[@]+"${extra[@]}"} -c "$S/$f.c" -o "$O/$f.o"
  objs+=("$O/$f.o")
done
"$CC" --sysroot="$SDK" -o "$B/bin/pngcrush" "${objs[@]}" "$STACK_O" -lm
check_undef "$B/bin/pngcrush"
