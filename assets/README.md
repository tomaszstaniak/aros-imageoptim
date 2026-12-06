# Icons

`runtime/imageoptim-64.png` is the program's Workbench icon (48 and 128 px copies beside
it): ImageOptim's own application icon, `imageoptim/ImageOptim.icns` of the pinned
upstream (8a4651e), reduced with `sips -s format png -z <size> <size>`.
`source/imageoptim-512.png` is its largest image. It is part of ImageOptim and comes under
the program's licence, the GNU GPL version 2 or later.

The drawer and ReadMe icons are Tabler Icons' outline folder and file-text, as Arca
uses them: `runtime/tabler/` the 64 px PNGs, `source/tabler/` the unmodified SVGs with
their revision and checksums. Tabler Icons are copyright Paweł Kuna, MIT licence
(`../licenses/tabler-icons-MIT.txt`).

`packaging/make-icons.py` turns the PNGs into AROS icons (PNG with an icOn chunk).
