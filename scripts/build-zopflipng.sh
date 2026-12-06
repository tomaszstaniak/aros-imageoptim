#!/bin/bash
# zopflipng (lossless PNG recompression) for one ABI: build/<abi>-<arch>/bin/zopflipng
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
S=$R/work/zopfli/src
O=$B/obj/zopfli; mkdir -p "$O"
objs=()
for f in zopfli/blocksplitter zopfli/cache zopfli/deflate zopfli/gzip_container zopfli/hash zopfli/katajainen zopfli/lz77 zopfli/squeeze zopfli/tree zopfli/util zopfli/zlib_container zopfli/zopfli_lib; do
  "$CC" "${CFLAGS[@]}" -c "$S/$f.c" -o "$O/$(basename $f).o"; objs+=("$O/$(basename $f).o")
done
for f in zopflipng/zopflipng_lib zopflipng/zopflipng_bin zopflipng/lodepng/lodepng zopflipng/lodepng/lodepng_util; do
  src=$S/$f.cc; [ -f "$src" ] || src=$S/$f.cpp
  "$CXX" --sysroot="$SDK" -O2 ${CXXFLAGS_T[@]+"${CXXFLAGS_T[@]}"} -Wall -c "$src" -o "$O/$(basename $f).o"; objs+=("$O/$(basename $f).o")
done
"$CXX" --sysroot="$SDK" ${CXX_LINK[@]+"${CXX_LINK[@]}"} -o "$B/bin/zopflipng" "${objs[@]}" "$STACK_O" ${CXX_RT[@]+"${CXX_RT[@]}"}
check_undef "$B/bin/zopflipng"
