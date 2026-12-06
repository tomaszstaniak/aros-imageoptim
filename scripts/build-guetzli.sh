#!/bin/bash
# guetzli (perceptual JPEG encoder, C++) for one ABI: build/<abi>-<arch>/bin/guetzli
# PNG input through the SDK's static libpng_nostdio (guetzli reads with png_set_read_fn).
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
S=$R/work/guetzli
O=$B/obj/guetzli; mkdir -p "$O"
objs=()
for f in "$S"/guetzli/*.cc "$S"/third_party/butteraugli/butteraugli/butteraugli.cc; do
  o=$O/$(basename "${f%.cc}").o
  "$CXX" --sysroot="$SDK" -std=c++11 -O3 ${CXXFLAGS_T[@]+"${CXXFLAGS_T[@]}"} -Wall -I"$S" -I"$S/third_party/butteraugli" -c "$f" -o "$o"
  objs+=("$o")
done
"$CXX" --sysroot="$SDK" ${CXX_LINK[@]+"${CXX_LINK[@]}"} -o "$B/bin/guetzli" "${objs[@]}" "$STACK_O" ${CXX_RT[@]+"${CXX_RT[@]}"} "$SDK/lib/libpng_nostdio.a" "$SDK/lib/libz.static.a" -lm
check_undef "$B/bin/guetzli"
