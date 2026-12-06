#!/bin/bash
# oxipng (lossless PNG optimiser, Rust) for one ABI: build/<abi>-<arch>/bin/oxipng
set -euo pipefail
exec "$(dirname "$0")/build-rust.sh" "${1:-v1}" oxipng oxipng --no-default-features --features binary,parallel,zopfli
