#!/bin/bash
# svgcleaner (SVG optimiser, Rust) for one ABI: build/<abi>-<arch>/bin/svgcleaner
set -euo pipefail
exec "$(dirname "$0")/build-rust.sh" "${1:-v1}" svgcleaner svgcleaner
