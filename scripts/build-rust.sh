#!/bin/bash
# scripts/build-rust.sh <abi> <id> <binary> [cargo build arguments...]
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:?abi}"
shift
exec python3 "$R/scripts/build-rust.py" "$IO_ABI" "$@"
