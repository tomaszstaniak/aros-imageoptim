#!/bin/bash
# Create work/<id> from the clean upstream/<id> pin and apply patches/<id>/series.
#   scripts/bootstrap.sh [id...]      (default: every id in upstreams.json)
# Fetches upstream/<id> at the pinned commit (or the pinned archive) when it is missing. Refuses to touch
# an existing work/<id>; move it away yourself after saving its changes.
set -euo pipefail
. "$(dirname "$0")/env.sh"
R=$IO_ROOT
ids=("$@")
[ ${#ids[@]} -gt 0 ] || ids=($(python3 -c 'import json,sys; print(" ".join(json.load(open(sys.argv[1]))["repositories"]))' "$R/upstreams.json"))
for id in "${ids[@]}"; do
  read -r kind url pin < <(python3 -c 'import json,sys; r=json.load(open(sys.argv[1]))["repositories"][sys.argv[2]]; print(*(("archive", r["archive"], r["sha256"]) if "archive" in r else ("git", r["url"], r["commit"])))' "$R/upstreams.json" "$id")
  u=$R/upstream/$id w=$R/work/$id
  if [ ! -d "$u/.git" ]; then
    if [ "$kind" = git ]; then
      git init -q "$u"; git -C "$u" remote add origin "$url"
      git -C "$u" fetch -q --depth 1 origin "$pin"; git -C "$u" checkout -q FETCH_HEAD
    else
      # A release archive without a Git history: checked by sha256, unpacked without its
      # top directory and committed once, so patches apply as for Git sources.
      a=$(mktemp); curl -sSfL -o "$a" "$url"
      [ "$(shasum -a 256 "$a" | cut -d' ' -f1)" = "$pin" ] || { echo "$id: archive sha256 differs from the pin" >&2; rm -f "$a"; exit 1; }
      mkdir -p "$u"; tar xzf "$a" -C "$u" --strip-components=1; rm -f "$a"
      git -C "$u" init -q; git -C "$u" add -A
      GIT_AUTHOR_DATE=2000-01-01T00:00:00Z GIT_COMMITTER_DATE=2000-01-01T00:00:00Z \
        git -C "$u" -c user.name=upstream -c user.email=upstream@invalid commit -q -m "$id archive sha256 $pin"
    fi
  fi
  if [ "$kind" = git ]; then
    [ "$(git -C "$u" rev-parse HEAD)" = "$pin" ] || { echo "$id: upstream/ is not at the pin $pin" >&2; exit 1; }
  fi
  commit=$(git -C "$u" rev-parse HEAD)
  if [ -e "$w" ]; then echo "$id: work/ exists, left as is"; continue; fi
  git -c advice.detachedHead=false clone -q "$u" "$w"; git -C "$w" checkout -q -b aros "$commit"
  s=$R/patches/$id/series
  if [ -f "$s" ]; then
    while IFS= read -r p || [ -n "$p" ]; do
      case $p in ''|'#'*) continue ;; esac
      git -C "$w" am -q --committer-date-is-author-date "$R/patches/$id/$p"
    done < "$s"
  fi
  echo "$id: work/ at $(git -C "$w" rev-parse --short HEAD)"
done
