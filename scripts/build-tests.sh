#!/bin/bash
# Test programs for the guest: build/<abi>-x86_64/bin/rexxsend (tests/v1/rexxsend.c).
set -euo pipefail
. "$(dirname "$0")/abi.sh" "${1:-v1}"
"$CC" "${CFLAGS[@]}" -Wno-pointer-sign -o "$B/bin/rexxsend" "$R/tests/v1/rexxsend.c"
check_undef "$B/bin/rexxsend"
"$CC" "${CFLAGS[@]}" -Wno-pointer-sign -o "$B/bin/clipput" "$R/tests/v1/clipput.c"
check_undef "$B/bin/clipput"
"$CC" "${CFLAGS[@]}" -Wno-pointer-sign -o "$B/bin/pastefail" "$R/tests/v1/pastefail.c" -lz
check_undef "$B/bin/pastefail"
"$CC" "${CFLAGS[@]}" -Wno-pointer-sign -o "$B/bin/clipfile" "$R/tests/v1/clipfile.c"
check_undef "$B/bin/clipfile"
"$CC" "${CFLAGS[@]}" -Wno-pointer-sign -o "$B/bin/breakcmd" "$R/tests/v1/breakcmd.c"
check_undef "$B/bin/breakcmd"
