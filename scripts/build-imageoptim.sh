#!/bin/bash
# ImageOptim for one ABI: engine, command line and window in one program,
# build/<abi>-<arch>/bin/ImageOptim (the compressors go to Tools/ beside it).
# The window compiles zunekit's zk_table, zk_list and zk_drop from IO_ZUNEKIT
# and links its text layer (libzktext.a: zk_text, utf8proc, HarfBuzz; built
# here with this ABI's toolchain and SDK) with freetype2.library.
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
S=$R/src
O=$B/obj/imageoptim; mkdir -p "$O"
objs=()
# zunekit: work/zunekit (scripts/bootstrap.sh zunekit) unless IO_ZUNEKIT names another checkout.
export IO_ZUNEKIT=${IO_ZUNEKIT:-$R/work/zunekit}
Z=$IO_ZUNEKIT/src
for f in engine/io_engine engine/io_proc engine/io_save engine/io_prefs engine/io_results cli/main gui/gui gui/clip; do
  o=$O/$(basename $f).o
  "$CC" "${CFLAGS[@]}" -Wextra -Wno-unused-parameter -Wno-pointer-sign -Wno-cast-function-type -Werror=implicit-function-declaration -I"$Z" -I"$SDK/include/freetype" -c "$S/$f.c" -o "$o"
  objs+=("$o")
done
if [ "$IO_ABI" = raspi ]; then
  # zunekit's script knows the PC targets; the Pi's compilers are passed in
  # (HarfBuzz uses only C++ headers, here libc++'s; nothing of it is linked).
  printf '#!/bin/sh\nexec %q -fsigned-char -femulated-tls "$@"\n' "$CC" > "$O/zk-cc"; chmod +x "$O/zk-cc"
  ZK_TC=$IO_TC ZK_SDK=$IO_SDK ZK_CC="$O/zk-cc" ZK_CXX="$CXX" ZK_AR="$AR" ZK_NM="$NM" \
    ZK_CXXFLAGS="${CXXFLAGS_T[*]}" "$IO_ZUNEKIT/scripts/build-textlib.sh" v1 "$O"
else
  ZK_TC=$IO_TC ZK_SDK=$IO_SDK "$IO_ZUNEKIT/scripts/build-textlib.sh" "$IO_ABI" "$O"
fi
for f in zk_table zk_list zk_list_core zk_dragout zk_dragout_core zk_drop; do
  o=$O/zk-$f.o
  "$CC" "${CFLAGS[@]}" -Wno-pointer-sign -I"$Z" -I"$SDK/include/freetype" -c "$Z/$f.c" -o "$o"
  objs+=("$o")
done
"$CC" --sysroot="$SDK" -o "$B/bin/ImageOptim" "${objs[@]}" "$STACK_O" "$O/libzktext.a" -lfreetype2 -lz -lm
check_undef "$B/bin/ImageOptim"
