#!/bin/bash
# Test programs for the guest: build/<abi>-x86_64/bin/rexxsend (tests/v1/rexxsend.c).
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
"$CC" "${CFLAGS[@]}" -Wno-pointer-sign -o "$B/bin/rexxsend" "$R/tests/v1/rexxsend.c"
check_undef "$B/bin/rexxsend"
"$CC" "${CFLAGS[@]}" -Wno-pointer-sign -o "$B/bin/clipput" "$R/tests/v1/clipput.c"
check_undef "$B/bin/clipput"
