#!/bin/bash
# Mainline v1 only: libgcc's unwind-dw2.o rebuilt without the guard that AROS's GCC
# patches put around __builtin_init_dwarf_reg_size_table before AROS 52bab89955
# (2026-09-13). Toolchains built before it catch no C++ throw: advpng aborted at its
# first call (pool v1-1, 2026-12-04). Output build/v1-x86_64/unwind-fix/unwind-dw2.o,
# linked ahead of libgcc into the C++ tools. Same recipe as Arca, Helix and the SVG
# icons port (AROS-dev docs/platform/v1-unwinder-register-table-20261103.md).
# Not needed once the toolchain is rebuilt from a mainline revision with that commit.
set -euo pipefail
. "$(dirname "$0")/abi.sh" v1
G0=${IO_V1_HOST_BUILD:?set in local.env}
G=$G0/gen/host/tools/crosstools/gnu/gcc
P=$G0/Ports/host/gcc/gcc-10.5.0/libgcc
out=$B/unwind-fix
mkdir -p "$out"
perl -0pe 's/#ifdef MD_FALLBACK_FRAME_STATE_FOR\n(  __builtin_init_dwarf_reg_size_table \(dwarf_reg_size_table\);\n)#endif\n/$1/' \
  "$P/unwind-dw2.c" > "$out/unwind-dw2.c"
! grep -B1 '__builtin_init_dwarf_reg_size_table (dwarf' "$out/unwind-dw2.c" | grep -q MD_FALLBACK \
  || { echo "guard not removed" >&2; exit 1; }
cd "$G/x86_64-aros/libgcc"
"$G/gcc/xgcc" -B"$G/gcc/" -B"$TC/x86_64-aros/bin/" -B"$TC/x86_64-aros/lib/" \
  -isystem "$TC/x86_64-aros/include" -isystem "$TC/x86_64-aros/sys-include" \
  -mcmodel=large -O2 -DIN_GCC -DCROSS_DIRECTORY_STRUCTURE -isystem ./include \
  -DIN_LIBGCC2 -fbuilding-libgcc -fno-stack-protector -I. -I../.././gcc \
  -I"$P" -I"$P/../gcc" -I"$P/../include" -fexceptions -fvisibility=hidden -DHIDE_EXPORTS \
  -c "$out/unwind-dw2.c" -o "$out/unwind-dw2.o"
"$NM" "$out/unwind-dw2.o" | grep -q ' dwarf_reg_size_table$' \
  || { echo "dwarf_reg_size_table missing: fix not effective" >&2; exit 1; }
echo "built $out/unwind-dw2.o"
