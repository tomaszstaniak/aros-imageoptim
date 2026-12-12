## Fixed

- A saved file no longer leaves its original behind as name.io-old when another program holds the old copy for a moment.
- Paste no longer touches a file of yours that happens to be named like the pasted picture plus .iopaste or .ioold. If the original picture cannot be put back after a failed paste, ImageOptim keeps it and tells you its name.
- Stop now stops a compressor in the middle of its work. Before, Stop (and Ctrl-C in the Shell) waited until the running compressor had finished, which could take minutes with a big picture at a slow level. OxiPNG is the exception: it still finishes the picture it is working on. Stopped files stay as they were.

## New

- The MozJPEG tools are now built with their SIMD code (SSE2 and AVX2 on PCs, Neon on the Raspberry Pi), as on other systems. On a PC the files they write were checked to be the same as before, byte for byte.

- Files can be dropped on ImageOptim in Dockbar, as on its Dock icon on a Mac. In Dockbar, set On drop to "Open the files" for the ImageOptim icon; the ReadMe has the steps.
- Only one window opens, also when ImageOptim is started twice at the same moment. Starting it again brings the open window to the front and adds the files to its list; a file that cannot be handed over is named in a message. The ARexx port has a new SHOW command.
- In Limpet, TAB after ImageOptim offers the Shell command's options.

## Changed to match the Mac version

- Guetzli runs whenever it is switched on, also without lossy minification. Switching it on in Settings sets the JPEG quality to at least 85 and switches on removing JPEG metadata, and warns that Guetzli is very slow. The Shell command's LOSSLESS option leaves Guetzli out.
- Lossy minification in the Tools menu is saved straight away, like the switch in Settings. The Shell command follows it unless you give LOSSY or LOSSLESS.

## Downloads

- `ImageOptim-1.9.3-r6-aros-x86_64-abiv1-pc.zip`: mainline AROS (ABIv1) on x86_64 PCs.
- `ImageOptim-1.9.3-r6-aros-aarch64-abiv1-raspi.zip`: AROS on the Raspberry Pi.

## Installation

`apkg upgrade imageoptim` updates an installed copy; your settings and the list of remembered files stay. New installations: `apkg install imageoptim`, PkgManager, or unpack the archive anywhere and keep the Tools and Catalogs drawers next to the program.
