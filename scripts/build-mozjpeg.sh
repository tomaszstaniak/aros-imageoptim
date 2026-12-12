#!/bin/bash
# mozjpeg as a static library (for jpegoptim) and its jpegtran: build/<abi>-<arch>/bin/jpegtran
# SIMD: on x86_64 the NASM sources as ELF64 objects (AROS x86_64 uses the System V
# calling convention), NASM from ASM_NASM or the PATH; on AArch64 the Neon
# intrinsics and assembly built by the cross compiler.
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
O=$B/mozjpeg
SIMD_ARGS=()
[ "$ARCH" = x86_64 ] && SIMD_ARGS=(-DCMAKE_ASM_NASM_OBJECT_FORMAT=elf64)
# The Neon dispatcher keeps its flags in THREAD_LOCAL variables. On the Pi that is
# emulated TLS, which calls pthread in these single-threaded tools: jpegoptim
# stopped with "semaphore in an illegal state" on the SMP nightly 20261207. Plain
# statics instead (as on x86_64, where the check fails by itself).
[ "$ARCH" = aarch64 ] && SIMD_ARGS=(-DHAVE_THREAD_LOCAL=FALSE)
rm -rf "$O"    # a cached configuration would keep old compiler flags
cmake -S "$R/work/mozjpeg" -B "$O" -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$R/scripts/cmake/aros.cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_EXE_LINKER_FLAGS="$STACK_O" \
  -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=ON -DREQUIRE_SIMD=ON -DWITH_TURBOJPEG=OFF \
  ${SIMD_ARGS[@]+"${SIMD_ARGS[@]}"} \
  -DPNG_SUPPORTED=OFF -DWITH_JAVA=OFF -DCMAKE_INSTALL_PREFIX="$B/prefix" >"$B/mozjpeg-cmake.log"
make -C "$O" -j8 jpeg-static jpegtran-static >"$B/mozjpeg-make.log" 2>&1 || { tail -30 "$B/mozjpeg-make.log"; exit 1; }
cp "$O/jpegtran-static" "$B/bin/jpegtran"
check_undef "$B/bin/jpegtran"
