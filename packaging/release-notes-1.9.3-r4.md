## Copy and paste

Copy puts the picture of the selected file on the clipboard, so you can paste it into a paint program. Copy as Data URL puts the file there as text (`data:image/png;base64,...`), ready for an HTML or CSS file; it takes finished files of up to 100 KB, as on the Mac.

Paste goes the other way. A picture on the clipboard, for example a screenshot copied in AROS Capture, is saved as a PNG file where you choose and optimized straight away. Text on the clipboard is read as file and drawer names, one per line.

## More from the Mac version

- Tools, Show columns adds Original size and Best tool as columns, or hides Size and Saved. The window remembers the choice.
- Quick Look (Amiga+Y, or right-click a row) shows the picture in MultiView.
- Select all (Amiga+A) in the Edit menu.
- Files that cannot be made any smaller are remembered, so adding the same drawer again does not run every compressor over them a second time. Again, lossy mode or other settings still run them. Delete ENVARC:ImageOptim.results to make ImageOptim forget the list.
- A new setting runs the compressors at low priority, so other programs stay quick while ImageOptim works.

## Fixed

- Menu shortcuts did nothing while the mouse pointer was over the file list.

## Downloads

- `ImageOptim-1.9.3-r4-aros-x86_64-abiv1-pc.zip`: mainline AROS (ABIv1) on x86_64 PCs.
- `ImageOptim-1.9.3-r4-aros-aarch64-abiv1-raspi.zip`: AROS on the Raspberry Pi.

## Installation

`apkg upgrade imageoptim` updates an installed copy; your settings stay. New installations: `apkg install imageoptim`, PkgManager, or unpack the archive anywhere and keep the Tools and Catalogs drawers next to the program.
