The first AROS release of ImageOptim. It makes PNG, JPEG, GIF and SVG files smaller by running several compressors on each file and keeping the smallest result. The pictures look exactly the same unless you switch on lossy mode.

Drop files or whole drawers onto the window and see how much each file saved. Again runs files once more for a little extra; right-click a row to open its drawer. The same work can be done from the Shell (`ImageOptim Work:Photos`) and through the ARexx port `IMAGEOPTIM.1`. Settings choose the compressors and quality for each format; the Shell command uses them too, and its options (LOSSY, LOSSLESS, QUALITY and others) change them for one command.

Included compressors: zopflipng, OxiPNG, AdvPNG, PNGCrush, pngquant, jpegoptim with MozJPEG, Guetzli, Gifsicle and svgcleaner.

## Downloads

- `ImageOptim-1.9.3-r1-aros-x86_64-abiv1-pc.zip`: mainline AROS (ABIv1) on x86_64 PCs.
- `ImageOptim-1.9.3-r1-aros-aarch64-abiv1-raspi.zip`: AROS on the Raspberry Pi.

These builds do not run on ABIv11 systems such as AROS One.

## Installation

`apkg install imageoptim`, or PkgManager, or unpack the archive anywhere and keep the Tools drawer next to the program. The ReadMe in the archive explains the window, the settings, every Shell option and the ARexx commands.

## Good to know

The optimized file replaces the original, and AROS has no Trash to keep the old version, so work on copies if you need the originals. By default metadata such as EXIF data and colour profiles is removed; Settings can keep it.

Known issue: Stop waits until the compressor that is running finishes, which can take a while for a big picture. Please report problems in the issues.
