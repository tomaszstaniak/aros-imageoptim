# Icons

`runtime/imageoptim-64.png` is the program's Workbench icon (48 and 128 px copies beside
it): our own drawing of a photograph with four arrows pressing in from the corners. It is
not ImageOptim's macOS artwork. `source/imageoptim-512.png` is the full-size drawing;
`scripts/render-icon.py` (needs Pillow) draws it again. Same licence as the program.

The drawer and ReadMe icons are Tabler Icons' outline folder and file-text, as Arca
uses them: `runtime/tabler/` the 64 px PNGs, `source/tabler/` the unmodified SVGs with
their revision and checksums. Tabler Icons are copyright Paweł Kuna, MIT licence
(`../licenses/tabler-icons-MIT.txt`).

`packaging/make-icons.py` turns the PNGs into AROS icons (PNG with an icOn chunk).
