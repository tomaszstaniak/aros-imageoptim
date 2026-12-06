## A way back from lossy results

AROS has no Trash, so until now an optimized file simply replaced the original. Switch on "Keep originals as name.bak" in Settings (or use KEEPORIGINALS in the Shell) and the original stays next to the file, for example holiday.jpg and holiday.bak.jpg. If you do not like the result, choose Revert to original from the Edit menu or the file's right-click menu, and the original goes back in place. Running a file again keeps its first original; an existing .bak file is never overwritten. Drawer searches skip .bak files. ARexx has a new REVERT command.

## The window in your language

ImageOptim now follows the language set in the Locale preferences, using the translations of ImageOptim for macOS: Czech, Danish, Dutch, Finnish, French, German, Italian, Norwegian, Polish, Portuguese (also Brazilian), Romanian, Russian, Slovak, Spanish, Swedish and Turkish. Polish is complete; in the other languages the texts that only the AROS version has stay in English for now. Menus and buttons use the system fonts, so letters your fonts lack look wrong there, just as in AROS's own programs; the file list always shows them right.

## Downloads

- `ImageOptim-1.9.3-r3-aros-x86_64-abiv1-pc.zip`: mainline AROS (ABIv1) on x86_64 PCs.
- `ImageOptim-1.9.3-r3-aros-aarch64-abiv1-raspi.zip`: AROS on the Raspberry Pi.

## Installation

`apkg upgrade imageoptim` updates an installed copy; your settings stay. New installations: `apkg install imageoptim`, PkgManager, or unpack the archive anywhere and keep the Tools and Catalogs drawers next to the program.
