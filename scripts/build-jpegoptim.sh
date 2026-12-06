#!/bin/bash
# jpegoptim linked with mozjpeg: build/<abi>-<arch>/bin/jpegoptim. Run build-mozjpeg.sh first.
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
S=$R/work/jpegoptim M=$B/mozjpeg
O=$B/obj/jpegoptim; mkdir -p "$O"
objs=()
for f in jpegoptim jpegdest misc; do
  "$CC" "${CFLAGS[@]}" -DHAVE_CONFIG_H -I"$R/src/config/jpegoptim" -I"$M" -I"$R/work/mozjpeg" -c "$S/$f.c" -o "$O/$f.o"
  objs+=("$O/$f.o")
done
"$CC" --sysroot="$SDK" -o "$B/bin/jpegoptim" "${objs[@]}" "$STACK_O" "$M/libjpeg.a" -lm
check_undef "$B/bin/jpegoptim"
