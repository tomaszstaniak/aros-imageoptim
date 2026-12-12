#!/bin/bash
# Make the release archive for one target from the current build of it:
#   packaging/make-package.sh <v1|raspi> <revision>        e.g. raspi 1
# Writes dist/ImageOptim-<version>-r<revision>-<target>.zip (target
# aros-x86_64-abiv1-pc or aros-aarch64-abiv1-raspi) with apkg-pack, so the
# archive carries its catalogue description, and adds it to dist/SHA256SUMS.
# The version is the program's (src/version.h). A file already in dist/ is
# never replaced: a new build needs a new revision.
#
# The archive holds the drawer ImageOptim and its icon. Inside: the program
# and its icon, Tools/ with the ten compressors, Catalogs/ with the window's
# languages, ReadMe, and Licences/ with
# every licence text, THIRD_PARTY_NOTICES and the source revision.
set -euo pipefail
T_ABI=${1:?usage: make-package.sh <v1|raspi> <revision>}
REV=${2:?usage: make-package.sh <v1|raspi> <revision>}
. "$(dirname "$0")/../scripts/abi.sh" "$T_ABI"
case $IO_ABI in
  v1) TARGET=aros-x86_64-abiv1-pc PKG_ARCH=x86_64
      TARGET_TEXT="mainline AROS (ABIv1) on x86_64 PCs" ;;
  raspi) TARGET=aros-aarch64-abiv1-raspi PKG_ARCH=aarch64
      TARGET_TEXT="AROS on the Raspberry Pi (AArch64, ABIv1; the native system, not PomAROS)" ;;
  *) echo "v1 or raspi" >&2; exit 2 ;;
esac
VER=$(sed -n 's/^#define IO_VERSION "\(.*\)"/\1/p' "$R/src/version.h")
APKG=${IO_APKG_PACK:?set in local.env: arospkg tools/apkg-pack}
OUT=$R/dist/ImageOptim-$VER-r$REV-$TARGET.zip
mkdir -p "$R/dist"
if [ -e "$OUT" ]; then echo "$OUT exists; delivered files are not replaced" >&2; exit 1; fi
TOOLS="zopflipng oxipng advpng pngcrush pngquant jpegoptim jpegtran gifsicle svgcleaner guetzli"
for f in ImageOptim $TOOLS; do
  [ -f "$B/bin/$f" ] || { echo "missing $B/bin/$f: build first" >&2; exit 1; }
done
got=$(set +o pipefail; strings -a "$B/bin/ImageOptim" | grep -a -m1 '^\$VER: ImageOptim ' | awk '{print $3}')
[ "$got" = "$VER" ] || { echo "ImageOptim was built as $got, not $VER: build again" >&2; exit 1; }
if [ -n "$(git -C "$R" status --porcelain -- src scripts packaging patches assets licenses upstreams.json)" ]; then
  echo "the source tree has uncommitted changes; commit before packaging" >&2; exit 1
fi
S=$(mktemp -d)
trap 'rm -rf "$S"' EXIT
D=$S/ImageOptim
mkdir -p "$D/Tools"
python3 "$R/packaging/make-icons.py" "$S/icons" >/dev/null
cp "$S/icons/drawer.info" "$S/ImageOptim.info"
cp "$B/bin/ImageOptim" "$D/ImageOptim"
cp "$S/icons/ImageOptim.info" "$D/ImageOptim.info"
for f in $TOOLS; do cp "$B/bin/$f" "$D/Tools/$f"; done
# Without debug information: it would carry the toolchain's build paths and is
# of no use to the user. Code and its relocations stay as built.
for f in "$D/ImageOptim" "$D"/Tools/*; do "$TC/$CROSS-strip" --strip-debug "$f"; done
python3 - "$R/packaging/ReadMe" "$D/ReadMe" "$TARGET_TEXT" <<'PY'
import sys
src, dst, target = sys.argv[1:4]
text = open(src).read()
assert "@TARGET@" in text
open(dst, "w").write(text.replace("@TARGET@", target))
PY
cp "$S/icons/ReadMe.info" "$D/ReadMe.info"
# TAB in Limpet: beside the program, where Limpet looks for Completions/<name>.
mkdir -p "$D/Completions"; cp "$R/packaging/Completions/ImageOptim" "$D/Completions/ImageOptim"
# The window's languages: PROGDIR:Catalogs/<language>/ImageOptim.catalog.
python3 "$R/scripts/make-catalogs.py" >/dev/null
for c in "$R"/build/catalogs/*/ImageOptim.catalog; do
  l=$(basename "$(dirname "$c")"); mkdir -p "$D/Catalogs/$l"; cp "$c" "$D/Catalogs/$l/"
done
python3 "$R/packaging/make-notices.py" "$IO_ABI" "$D/Licences" >/dev/null
{
  echo "ImageOptim $VER, AROS revision $REV, for $TARGET_TEXT"
  echo "aros-imageoptim $(git -C "$R" rev-parse HEAD)"
  echo "zunekit $(git -C "${IO_ZUNEKIT:-$R/work/zunekit}" rev-parse HEAD)"
  echo "built $(date -u +%Y-%m-%d)"
} >"$D/Licences/Revision"
sed -e "s/@VERSION@/$VER/" -e "s/@REVISION@/$REV/" -e "s/@ARCH@/$PKG_ARCH/" \
    -e "s/@TAG@/v$VER-r$REV/" "$R/packaging/ImageOptim.arospkg.toml" >"$S/ImageOptim.arospkg.toml"
# Nothing in the package may name a path of the machine it was built on.
leak=$(grep -r -l -a -E "/Users/|/Volumes/|/home/|$(whoami)" "$S" || true)
if [ -n "$leak" ]; then echo "host paths in: $leak" >&2; exit 1; fi
EPOCH=$(git -C "$R" log -1 --format=%ct)
python3 "$APKG" build "$D" --output "$OUT" --epoch "$EPOCH"
python3 "$APKG" check "$OUT"
( cd "$R/dist" && shasum -a 256 "$(basename "$OUT")" >>SHA256SUMS )
ls -l "$OUT"
tail -1 "$R/dist/SHA256SUMS"
