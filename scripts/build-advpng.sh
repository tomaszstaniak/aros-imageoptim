#!/bin/bash
# advpng (advancecomp, 7-Zip deflate recompression of PNG) for one ABI: build/<abi>-<arch>/bin/advpng
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
S=$R/work/advancecomp
O=$B/obj/advpng; mkdir -p "$O"
INC=(-DHAVE_CONFIG_H -I"$R/src/config/advancecomp" -I"$S" -I"$S/lib")
objs=()
for f in repng pngex compress siglock file data \
         7z/7zdeflate 7z/7zlzma 7z/AriBitCoder 7z/CRC 7z/DeflateDecoder 7z/DeflateEncoder 7z/HuffmanEncoder \
         7z/IInOutStreams 7z/InByte 7z/LenCoder 7z/LiteralCoder 7z/LSBFDecoder 7z/LSBFEncoder 7z/LZMA \
         7z/LZMADecoder 7z/LZMAEncoder 7z/OutByte 7z/WindowIn 7z/WindowOut; do
  o=$O/$(basename $f).o
  "$CXX" --sysroot="$SDK" -std=gnu++98 -O2 ${CXXFLAGS_T[@]+"${CXXFLAGS_T[@]}"} -Wall "${INC[@]}" -c "$S/$f.cc" -o "$o"; objs+=("$o")
done
for f in lib/error lib/fz lib/png lib/snstring getopt snprintf; do
  o=$O/$(basename $f).o
  "$CC" "${CFLAGS[@]}" "${INC[@]}" -c "$S/$f.c" -o "$o"; objs+=("$o")
done
"$CXX" --sysroot="$SDK" ${CXX_LINK[@]+"${CXX_LINK[@]}"} -o "$B/bin/advpng" "${objs[@]}" "$STACK_O" ${CXX_RT[@]+"${CXX_RT[@]}"} "$SDK/lib/libz.static.a"
check_undef "$B/bin/advpng"
