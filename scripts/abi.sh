# Source from the build scripts: . "$(dirname "$0")/abi.sh" <abi>
# One toolchain, SDK and build directory per ABI; binaries do not cross ABIs.
#   v1      mainline AROS (ABIv1) x86_64: IO_TOOLCHAIN_V1, IO_SDK_V1
#   abiv11  AROS ABIv11 x86_64:           IO_TOOLCHAIN_ABIV11, IO_SDK_ABIV11
#   raspi   Raspberry Pi AArch64 ABIv1:   IO_TOOLCHAIN_RASPI (bin directory with
#           aarch64-aros-clang), IO_SDK_RASPI, IO_CXXRT_RASPI (LLVM libc++ for AROS)
. "$(dirname "${BASH_SOURCE[0]}")/env.sh"
IO_ABI=${1:-v1}
ARCH=x86_64 CROSS=x86_64-aros CCNAME=gcc CXXNAME=g++
case $IO_ABI in
  v1)
    : "${IO_TOOLCHAIN_V1:?set in local.env}" "${IO_SDK_V1:?set in local.env}"
    TC=$IO_TOOLCHAIN_V1 SDK=$IO_SDK_V1 ;;
  abiv11)
    : "${IO_TOOLCHAIN_ABIV11:?set in local.env}" "${IO_SDK_ABIV11:?set in local.env}"
    TC=$IO_TOOLCHAIN_ABIV11 SDK=$IO_SDK_ABIV11 ;;
  raspi)
    : "${IO_TOOLCHAIN_RASPI:?set in local.env}" "${IO_SDK_RASPI:?set in local.env}" "${IO_CXXRT_RASPI:?set in local.env}"
    TC=$IO_TOOLCHAIN_RASPI SDK=$IO_SDK_RASPI
    ARCH=aarch64 CROSS=aarch64-aros CCNAME=clang CXXNAME=clang++
    export RPI_SDK=$SDK ;;
  *) echo "unknown ABI \"$IO_ABI\": v1, abiv11 or raspi" >&2; exit 2 ;;
esac
R=$IO_ROOT
B=$R/build/$IO_ABI-$ARCH
CC="$TC/$CROSS-$CCNAME"
CXX="$TC/$CROSS-$CXXNAME"
AR="$TC/$CROSS-ar"
NM="$TC/$CROSS-nm"
# Paths of this machine must not end up in the programs (__FILE__ in asserts,
# debug information): the source, SDK, toolchain and zunekit directories are
# written as fixed names.
PMAP=(-ffile-prefix-map="$R"=/aros-imageoptim -ffile-prefix-map="$SDK"=/sdk -ffile-prefix-map="$TC"=/toolchain
      -ffile-prefix-map="${IO_ZUNEKIT:-$R/work/zunekit}"=/zunekit)
[ "$IO_ABI" = raspi ] && PMAP+=(-ffile-prefix-map="$IO_CXXRT_RASPI"=/cxxrt)
CFLAGS=(--sysroot="$SDK" -O2 -Wall -Werror=implicit-function-declaration "${PMAP[@]}")
# C++ compile flags (CXXFLAGS_T) and link flags (CXX_LINK) of the target.
CXXFLAGS_T=("${PMAP[@]}") CXX_LINK=()
if [ "$IO_ABI" = raspi ]; then
  # Plain char signed as on x86; no native TLS (the Pi loader refuses it);
  # C++ with LLVM's libc++, libc++abi and libunwind for AROS, linked statically.
  CFLAGS+=(-fsigned-char -femulated-tls)
  CXXFLAGS_T+=(-fsigned-char -femulated-tls -nostdinc++ -isystem "$IO_CXXRT_RASPI/include/c++/v1")
  CXX_LINK=(-L"$IO_CXXRT_RASPI/lib" -stdlib=libc++ -femulated-tls)
fi
mkdir -p "$B/obj" "$B/bin"

# Linked into every tool: the minimum stack and the Stop check (src/aros/tool.c).
STACK_O=$B/obj/stack.o
"$CC" "${CFLAGS[@]}" -c "$R/src/aros/tool.c" -o "$STACK_O"
export IO_STACK_O=$STACK_O

# collect-aros can exit 0 with unresolved symbols left; check ourselves.
check_undef() {
  local undef
  undef=$("$NM" -u "$1" | grep -v ' w ' || true)
  if [ -n "$undef" ]; then echo "unresolved symbols in $1:"; echo "$undef"; return 1; fi
  # The Pi loader cannot load a program with native TLS.
  if [ "$IO_ABI" = raspi ] && { "$TC/$CROSS-readelf" -SW "$1" | grep -Eq '\.(tdata|tbss)([[:space:].]|$)' ||
                                "$TC/$CROSS-readelf" -rW "$1" | grep -q R_AARCH64_TLS; }; then
    echo "native TLS in $1"; return 1
  fi
  ls -l "$1"
}
export IO_TC=$TC IO_SDK=$SDK IO_ARCH=$ARCH IO_CROSS=$CROSS IO_CCNAME=$CCNAME IO_PREFIX_MAP="${PMAP[*]}"

# C++ tools on mainline v1 link the rebuilt unwinder ahead of libgcc
# (scripts/build-unwind-fix-v1.sh); without it no C++ throw is caught.
CXX_RT=()
# A toolchain whose libgcc has dwarf_reg_size_table (built at or after AROS
# 52bab89955) needs none.
if [ "$IO_ABI" = v1 ] && [ "$(basename "$0")" != build-unwind-fix-v1.sh ]; then
  _lg=$("$CC" --sysroot="$SDK" -print-libgcc-file-name)
  if ! "$AR" p "$_lg" unwind-dw2.o 2>/dev/null >"$B/obj/libgcc-unwind-dw2.o" ||
     ! "$NM" "$B/obj/libgcc-unwind-dw2.o" | awk '$3 == "dwarf_reg_size_table" { f = 1 } END { exit !f }'; then
    [ -f "$B/unwind-fix/unwind-dw2.o" ] || "$R/scripts/build-unwind-fix-v1.sh" >/dev/null
    # The unwinder and libgcc's emulated TLS (emutls.o) call pthread_*. For an
    # undefined pthread_* symbol collect-aros adds libpthread.a from the AROS
    # build tree its toolchain was made in (a path built into it), which need
    # not exist any more; so both are joined here with the members they need
    # from the SDK's libpthread.a, in one relocatable object.
    "$AR" p "$_lg" emutls.o > "$B/unwind-fix/emutls.o"
    "$TC/$CROSS-ld" -r -o "$B/unwind-fix/unwind-dw2-pthread.o" "$B/unwind-fix/unwind-dw2.o" \
      "$B/unwind-fix/emutls.o" "$SDK/lib/libpthread.a"
    CXX_RT=("$B/unwind-fix/unwind-dw2-pthread.o")
  fi
fi
