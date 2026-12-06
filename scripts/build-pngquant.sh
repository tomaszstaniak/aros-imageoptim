#!/bin/bash
# pngquant 3 (lossy PNG, Rust + C, libimagequant from ImageOptim's submodule pin) for one ABI:
# build/<abi>-<arch>/bin/pngquant. libpng and zlib are built in statically; no lcms2.
set -euo pipefail
export IO_RUST_OVERLAY="libimagequant=lib"
exec "$(dirname "$0")/build-rust.sh" "${1:-v1}" pngquant pngquant --no-default-features --features png-static,z-static
