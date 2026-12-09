## Fixed

- Paste could lose a file. When you pasted a picture under the name of an existing file and the disk was full, the old file was deleted and the new one was not written. ImageOptim now writes the new PNG beside the old file first and replaces the old file only when that has worked.
- Again did not always run the compressors on a JPEG that ImageOptim remembered as fully optimized; it only reported "File cannot be optimized any further". Again now always runs them.

## AROS Capture

A screenshot copied in AROS Capture pastes into ImageOptim with every pixel as Capture saved it. Checked with AROS Capture 0.1.2 on the Raspberry Pi.

## Downloads

- `ImageOptim-1.9.3-r5-aros-x86_64-abiv1-pc.zip`: mainline AROS (ABIv1) on x86_64 PCs.
- `ImageOptim-1.9.3-r5-aros-aarch64-abiv1-raspi.zip`: AROS on the Raspberry Pi.

## Installation

`apkg upgrade imageoptim` updates an installed copy; your settings and the list of remembered files stay. New installations: `apkg install imageoptim`, PkgManager, or unpack the archive anywhere and keep the Tools and Catalogs drawers next to the program.
