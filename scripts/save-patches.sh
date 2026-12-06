#!/bin/bash
# Export the commits of work/<id> after the pin as numbered patches in patches/<id>/
# and rewrite patches/<id>/series in commit order. Uncommitted changes are refused.
#   scripts/save-patches.sh <id>
# Each commit message carries the patch header (Title, Repository, Base-Commit, ...).
set -euo pipefail
. "$(dirname "$0")/env.sh"
R=$IO_ROOT id=${1:?id}
w=$R/work/$id d=$R/patches/$id
commit=$(git -C "$R/upstream/$id" rev-parse HEAD)
[ -z "$(git -C "$w" status --porcelain)" ] || { echo "$id: work/ has uncommitted changes" >&2; exit 1; }
mkdir -p "$d"
tmp=$(mktemp -d)
git -C "$w" format-patch -q --no-signature --zero-commit -N -o "$tmp" "$commit..HEAD"
find "$d" -name '[0-9][0-9][0-9][0-9]-*.patch' -delete
: > "$d/series"
for p in "$tmp"/*.patch; do
  [ -e "$p" ] || continue
  mv "$p" "$d/"; basename "$p" >> "$d/series"
done
rmdir "$tmp"
cat "$d/series"
