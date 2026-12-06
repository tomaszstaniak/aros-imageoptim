#!/bin/bash
# gifsicle with lossy GIF compression (giflossy) for one ABI: build/<abi>-<arch>/bin/gifsicle
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
S=$R/work/gifsicle/src
O=$B/obj/gifsicle; mkdir -p "$O"
objs=()
for f in clp fmalloc giffunc gifread gifunopt merge optimize quantize support xform gifsicle gifwrite; do
  "$CC" "${CFLAGS[@]}" -DHAVE_CONFIG_H -I"$R/src/config/gifsicle" -I"$R/work/gifsicle/include" -c "$S/$f.c" -o "$O/$f.o"
  objs+=("$O/$f.o")
done
"$CC" --sysroot="$SDK" -o "$B/bin/gifsicle" "${objs[@]}" "$STACK_O" -lm
check_undef "$B/bin/gifsicle"
