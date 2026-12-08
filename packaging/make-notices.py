#!/usr/bin/env python3
"""Write the Licences drawer of a package: every licence text of what the
package's programs contain, and THIRD_PARTY_NOTICES naming each part.

    packaging/make-notices.py <v1|raspi> OUTPUT_DIR

Reads the pinned sources in work/, upstreams.json, the Rust builds in
build/<target>/rust/*/ (the crates cargo fetched for them), zunekit's
third_party/ (IO_ZUNEKIT) and, for the Pi, the LLVM C++ runtime (IO_CXXRT_RASPI).
"""
import json
import os
import re
import shutil
import sys
from pathlib import Path

R = Path(__file__).resolve().parents[1]
target, out = sys.argv[1], Path(sys.argv[2])
arch = "aarch64" if target == "raspi" else "x86_64"
B = R / "build" / f"{target}-{arch}"
up = json.loads((R / "upstreams.json").read_text())["repositories"]
zk = Path(os.environ.get("IO_ZUNEKIT") or R / "work/zunekit")
out.mkdir(parents=True, exist_ok=True)


def pin(cid):
    u = up[cid]
    return u.get("commit") or u.get("archive", "")


def copy(src, name):
    shutil.copyfile(src, out / name)
    return name


def comment_block(path, start, end):
    """The lines of a C comment between two markers, without the comment stars."""
    lines, on = [], False
    for line in Path(path).read_text(errors="replace").splitlines():
        if start in line:
            on = True
        if on:
            lines.append(re.sub(r"^\s*\*\s?", "", line).rstrip())
        if on and end in line:
            break
    return "\n".join(lines).strip() + "\n"


parts = []  # (what, where it is, licence, file)

parts.append(("ImageOptim (the program; this AROS port)", f"github.com/ImageOptim/ImageOptim {pin('imageoptim')}",
              "GPL-2.0-or-later", copy(R / "work/imageoptim/LICENSE", "ImageOptim-GPL-2.0.txt")))
parts.append(("zopflipng (Tools/zopflipng)", f"ImageOptim's zopfli {pin('zopfli')}",
              "Apache-2.0", copy(R / "work/zopfli/COPYING", "zopfli-Apache-2.0.txt")))
parts.append(("oxipng (Tools/oxipng)", f"github.com/shssoichiro/oxipng {pin('oxipng')}",
              "MIT", copy(R / "work/oxipng/LICENSE", "oxipng-MIT.txt")))
parts.append(("pngquant with libimagequant (Tools/pngquant)",
              f"pngquant {pin('pngquant')}, libimagequant {pin('libimagequant')}",
              "GPL-3.0-or-later, with the original pngquant notices",
              copy(R / "work/pngquant/COPYRIGHT", "pngquant-COPYRIGHT.txt")))
copy(R / "work/libimagequant/COPYRIGHT", "libimagequant-COPYRIGHT.txt")
parts.append(("advpng (Tools/advpng, AdvanceCOMP)", f"github.com/amadvance/advancecomp {pin('advancecomp')}",
              "GPL-2.0 (or later, as its sources say)", copy(R / "work/advancecomp/COPYING", "advancecomp-GPL-2.0.txt")))
parts.append(("pngcrush (Tools/pngcrush), with the libpng and zlib it includes", "pngcrush 1.8.10",
              "pngcrush licence (permissive)", copy(R / "work/pngcrush/LICENSE", "pngcrush-LICENSE.txt")))
parts.append(("jpegtran and the JPEG library in jpegoptim (MozJPEG)", f"ImageOptim's mozjpeg {pin('mozjpeg')}",
              "IJG licence, BSD-3-Clause, zlib", copy(R / "work/mozjpeg/LICENSE.md", "mozjpeg-LICENSE.md")))
copy(R / "work/mozjpeg/README.ijg", "mozjpeg-README.ijg")
parts.append(("jpegoptim (Tools/jpegoptim)", f"github.com/tjko/jpegoptim {pin('jpegoptim')}",
              "GPL-2.0-or-later", copy(R / "work/jpegoptim/COPYING", "jpegoptim-GPL.txt")))
parts.append(("gifsicle with lossy compression (Tools/gifsicle, giflossy)", f"github.com/pornel/giflossy {pin('gifsicle')}",
              "GPL-2.0", copy(R / "work/gifsicle/COPYING", "gifsicle-GPL-2.0.txt")))
parts.append(("svgcleaner (Tools/svgcleaner)", f"github.com/RazrFalcon/svgcleaner {pin('svgcleaner')}",
              "GPL-2.0", copy(R / "work/svgcleaner/LICENSE.txt", "svgcleaner-GPL-2.0.txt")))
parts.append(("Guetzli (Tools/guetzli)", f"github.com/google/guetzli {pin('guetzli')}",
              "Apache-2.0", copy(R / "work/guetzli/LICENSE", "guetzli-Apache-2.0.txt")))

# libpng and zlib, linked into guetzli, advpng (the SDK's static libraries; zlib also into ImageOptim),
# pngcrush (its own copies) and pngquant (libpng-sys, libz-sys)
crates_src = sorted(B.glob("rust/*/cargo-home/registry/src/*"))
png_h = next((p / "vendor/png.h" for d in crates_src for p in d.glob("libpng-sys-*") if (p / "vendor/png.h").exists()),
             R / "work/pngcrush/png.h")
(out / "libpng-LICENSE.txt").write_text(comment_block(png_h, "COPYRIGHT NOTICE, DISCLAIMER, and LICENSE", "END OF COPYRIGHT NOTICE"))
(out / "zlib-LICENSE.txt").write_text(comment_block(R / "work/pngcrush/zlib.h", "Copyright (C)", "madler@alumni.caltech.edu"))
parts.append(("libpng (in guetzli, advpng, pngcrush, pngquant)", "PNG Reference Library", "libpng licence version 2",
              "libpng-LICENSE.txt"))
parts.append(("zlib (in ImageOptim, advpng, guetzli, pngcrush, pngquant, oxipng)", "zlib", "zlib licence", "zlib-LICENSE.txt"))

# Compiled into the ImageOptim program from zunekit
parts.append(("zunekit (window classes compiled into ImageOptim)", "github.com/tomaszstaniak/zunekit",
              "MIT", copy(zk / "LICENSE", "zunekit-MIT.txt")))
parts.append(("HarfBuzz (text shaping, in ImageOptim)", "zunekit third_party/harfbuzz",
              "Old MIT licence", copy(zk / "third_party/harfbuzz/COPYING", "HarfBuzz-COPYING.txt")))
parts.append(("utf8proc (in ImageOptim)", "zunekit third_party/utf8proc",
              "MIT and Unicode data licence", copy(zk / "third_party/utf8proc/LICENSE.md", "utf8proc-LICENSE.md")))
parts.append(("Icons of the drawer and ReadMe (Tabler Icons)", "github.com/tabler/tabler-icons",
              "MIT", copy(R / "licenses/tabler-icons-MIT.txt", "tabler-icons-MIT.txt")))

if target == "raspi":
    # Upstream licence texts of the runtime (llvm-project 20.1.0), kept in licenses/
    # with the runtime's pins, as Arca ships them.
    for f in ("LLVM-LICENSE.TXT", "LLVM-libcxxabi-LICENSE.TXT", "LLVM-libunwind-LICENSE.TXT", "LLVM-runtime-PINS.txt"):
        copy(R / "licenses" / f, f)
    parts.append(("LLVM libc++, libc++abi, libunwind 20.1 (in zopflipng, advpng, guetzli)",
                  "llvm-project 20.1.0 with AROS's patches (LLVM-runtime-PINS.txt)",
                  "Apache-2.0 WITH LLVM-exception", "LLVM-LICENSE.TXT"))

# Rust: the standard library and every crate cargo fetched for the three Rust tools
rust_dir = out / "Rust"
rust_dir.mkdir(exist_ok=True)
crates = {}
for d in crates_src:
    for c in sorted(p for p in d.iterdir() if p.is_dir()):
        texts = [p for p in c.iterdir() if p.is_file() and re.match(r"(?i)(licen[cs]e|copying|copyright|notice|unlicense)", p.name)]
        meta = (c / "Cargo.toml").read_text(errors="replace") if (c / "Cargo.toml").exists() else ""
        lic = re.search(r'^license\s*=\s*"([^"]+)"', meta, re.M)
        crates[c.name] = (lic.group(1) if lic else "see the crate", texts)
mit_any = apache_any = None
for name, (lic, texts) in crates.items():
    if texts:
        dst = rust_dir / name
        dst.mkdir(exist_ok=True)
        for t in texts:
            shutil.copyfile(t, dst / t.name)
            if not mit_any and re.match(r"(?i)license-mit", t.name):
                mit_any = t
            if not apache_any and re.match(r"(?i)license-apache", t.name):
                apache_any = t
# Crates whose archive carries no licence text: the standard texts of their licence.
if mit_any:
    shutil.copyfile(mit_any, rust_dir / "MIT-standard-text.txt")
if apache_any:
    shutil.copyfile(apache_any, rust_dir / "Apache-2.0-standard-text.txt")
with (rust_dir / "CRATES.txt").open("w") as f:
    f.write("Rust crates built into oxipng, pngquant and svgcleaner (and their build tools),\n"
            "with the licence each declares. A drawer of the same name holds the crate's own\n"
            "licence files; crates without one use the standard texts in this drawer.\n\n")
    for name, (lic, texts) in crates.items():
        f.write(f"{name}: {lic}{'' if texts else ' (no licence file in the crate)'}\n")
    f.write("\nThe Rust standard library (built into the same tools): MIT OR Apache-2.0,\n"
            "Copyright The Rust Project Developers, through rust-aros (MIT) for AROS.\n")
parts.append(("Rust crates and the Rust standard library (in oxipng, pngquant, svgcleaner)", "see Rust/CRATES.txt",
              "mostly MIT OR Apache-2.0; each listed", "Rust/"))

with (out / "THIRD_PARTY_NOTICES").open("w") as f:
    f.write("ImageOptim for AROS and the programs it runs\n"
            "============================================\n\n"
            "ImageOptim for AROS is free software under the GNU General Public License,\n"
            "version 2 or later. The compressors in its Tools drawer are separate programs,\n"
            "each under its own licence, listed below with the file that holds its text.\n"
            "The sources of everything here, with the AROS changes, are at\n"
            "https://github.com/tomaszstaniak/aros-imageoptim (see Source in the ReadMe).\n\n")
    for what, where, lic, fname in parts:
        f.write(f"{what}\n  source:  {where}\n  licence: {lic}\n  text:    {fname}\n\n")
    f.write("This software is based in part on the work of the Independent JPEG Group\n"
            "(jpegtran and the JPEG library in jpegoptim).\n")
print(out)
