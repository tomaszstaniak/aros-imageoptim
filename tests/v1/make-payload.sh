#!/bin/bash
# Assemble a guest test payload: build/test-payload-<script>/ with ImageOptim, its
# Tools/, generated inputs in img/ and tests/v1/<script>.script as run-io.
#   tests/v1/make-payload.sh <script> [abi]
# Stage it with the pool's vm.sh prepare --input; in the guest:
#   UnZip -q POOLINPUT:payload.zip -d RAM:io
#   Execute RAM:io/run-io RESULTS:runs/<run-id>
set -euo pipefail
name=${1:?script name}
R=$(cd "$(dirname "$0")/../.." && pwd)
abi=${2:-v1}
case $abi in raspi) arch=aarch64 ;; *) arch=x86_64 ;; esac
B=$R/build/$abi-$arch/bin
P=$R/build/test-payload-$name-$abi
rm -rf "$P"
mkdir -p "$P/ImageOptim/Tools" "$P/img"
cp "$B/ImageOptim" "$P/ImageOptim/"
# the window's languages, as the package has them
[ -d "$R/build/catalogs" ] && for c in "$R"/build/catalogs/*/ImageOptim.catalog; do
  l=$(basename "$(dirname "$c")"); mkdir -p "$P/ImageOptim/Catalogs/$l"; cp "$c" "$P/ImageOptim/Catalogs/$l/"
done
for t in zopflipng oxipng advpng pngcrush pngquant jpegoptim jpegtran gifsicle svgcleaner guetzli; do
  cp "$B/$t" "$P/ImageOptim/Tools/"
done
# Inputs: from the pinned sources, so every run uses the same bytes.
cp "$R/work/imageoptim/imageoptim/Backend/Tests/unoptimized.png" "$P/img/a.png"
python3 -c 'import sys; b=bytearray(open(sys.argv[1],"rb").read()); b[len(b)//2]^=0xFF; open(sys.argv[2],"wb").write(b)' \
  "$P/img/a.png" "$P/img/a2.png"
printf 'my own file, not a leftover\n' > "$P/img/mine.txt"
cp "$R/work/mozjpeg/testimages/testorig.jpg" "$P/img/a.jpg"
cp "$R/work/gifsicle/logo.gif" "$P/img/a.gif"
cp "$R/work/guetzli/guetzli.svg" "$P/img/a.svg"
if [ "$name" = long ]; then
  L=$P/img/long; mkdir -p "$L"
  python3 "$R/tests/v1/gen-images.py" "$L"
  sips -s format jpeg -s formatOptions 95 "$L/big-rgb.png" --out "$L/big.jpg" >/dev/null
  for b in vgl_5674_0098 vgl_6434_0018a vgl_6548_0026a nightshot_iso_100; do
    sips -s format png "$R/work/mozjpeg/testimages/$b.bmp" --out "$L/$b.png" >/dev/null
  done
  sips -s format gif "$R/work/mozjpeg/testimages/vgl_6548_0026a.bmp" --out "$L/vgl.gif" >/dev/null
  cp "$R/work/mozjpeg/testimages/testimgint.jpg" "$R/work/mozjpeg/testimages/testimgari.jpg" "$L/"
  cp "$R/work/gifsicle/logo1.gif" "$L/"
  cp "$P/img/a.png" "$P/img/a.jpg" "$P/img/a.gif" "$P/img/a.svg" "$L/"
fi
if [ "$name" = release ]; then
  # RELEASE_ZIP: the archive under test; APKG_ZIP: arospkg's for the same target.
  cp "$R/tests/v1/release-end.script" "$P/release-end"
  if [ "$abi" = raspi ]; then
    # the Pi has no UnZip: the archive's drawer and apkg are staged unpacked
    mkdir -p "$P/Inst" "$P/apkg-x"; ( cd "$P/Inst" && unzip -q "$RELEASE_ZIP" ); ( cd "$P/apkg-x" && unzip -q "$APKG_ZIP" )
  else
    cp "$RELEASE_ZIP" "$P/"; mkdir -p "$P/apkg-x"; ( cd "$P/apkg-x" && unzip -q "$APKG_ZIP" )
  fi
  a=$(find "$P/apkg-x" -type f -name apkg | head -1); mkdir -p "$P/apkg"; cp "$a" "$P/apkg/apkg"; rm -rf "$P/apkg-x"
fi
if [ "$name" = keep ]; then cp "$R/tests/v1/keep-end.script" "$P/keep-end"; fi
if [ "$name" = r4 ]; then
  cp "$R/tests/v1/r4-end.script" "$P/r4-end"
  sips -s format png "$P/img/a.jpg" --out "$P/img/b.png" >/dev/null
fi
if [ "$name" = pi ]; then
  cp "$R/tests/v1/pi-end.script" "$P/pi-end"
  printf 'LossyEnabled=1\nJpegOptimMaxQuality=85\nGuetzliEnabled=1\n' > "$P/guetzli.prefs"
fi
if [ "$name" = safety ]; then
  G=$(mktemp -d); python3 "$R/tests/v1/gen-images.py" "$G" >/dev/null
  sips -z 3000 4000 -s format jpeg -s formatOptions 95 "$G/big-rgb.png" --out "$P/img/huge.jpg" >/dev/null
  rm -rf "$G"
  for x in use save stop stopped wp end; do cp "$R/tests/v1/safety-$x.script" "$P/safety-$x"; done
  printf 'LossyEnabled=1\nJpegOptimMaxQuality=70\nGuetzliEnabled=0\n' > "$P/env-70.prefs"
  printf 'LossyEnabled=1\nJpegOptimMaxQuality=90\nGuetzliEnabled=0\n' > "$P/envarc-90.prefs"
fi
if [ "$name" = gui3 ]; then
  G=$(mktemp -d); python3 "$R/tests/v1/gen-images.py" "$G" >/dev/null
  sips -s format jpeg -s formatOptions 95 "$G/big-rgb.png" --out "$P/img/big.jpg" >/dev/null
  # 4000x3000: a JPEG run long enough to switch Lossy while it works
  sips -z 3000 4000 -s format jpeg -s formatOptions 95 "$G/big-rgb.png" --out "$P/img/huge.jpg" >/dev/null
  rm -rf "$G"
  sips -s format png "$P/img/a.jpg" --out "$P/img/b.png" >/dev/null
  cp "$R/tests/v1/gui3-end.script" "$P/gui3-end"
fi
[ "$name" = prefs ] && cp "$R/tests/v1/prefs-cli.script" "$P/prefs-cli"
cp "$R/tests/v1/$name.script" "$P/run-io"
for x in rexx-check rexx-lock rexx-status; do cp "$R/tests/v1/$x.script" "$P/$x"; done
[ -f "$B/rexxsend" ] && cp "$B/rexxsend" "$P/"
[ -f "$B/clipput" ] && cp "$B/clipput" "$P/"
[ -f "$B/pastefail" ] && cp "$B/pastefail" "$P/"
[ -f "$B/clipfile" ] && cp "$B/clipfile" "$P/"
echo "$P"
