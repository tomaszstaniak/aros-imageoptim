#!/bin/bash
# mozjpeg as a static library (for jpegoptim) and its jpegtran: build/<abi>-<arch>/bin/jpegtran
# No SIMD: the NASM sources need an AROS object format setup that is not done yet.
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
O=$B/mozjpeg
rm -rf "$O"    # a cached configuration would keep old compiler flags
cmake -S "$R/work/mozjpeg" -B "$O" -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$R/scripts/cmake/aros.cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_EXE_LINKER_FLAGS="$STACK_O" \
  -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=OFF -DWITH_TURBOJPEG=OFF \
  -DPNG_SUPPORTED=OFF -DWITH_JAVA=OFF -DCMAKE_INSTALL_PREFIX="$B/prefix" >"$B/mozjpeg-cmake.log"
make -C "$O" -j8 jpeg-static jpegtran-static >"$B/mozjpeg-make.log" 2>&1 || { tail -30 "$B/mozjpeg-make.log"; exit 1; }
cp "$O/jpegtran-static" "$B/bin/jpegtran"
check_undef "$B/bin/jpegtran"
