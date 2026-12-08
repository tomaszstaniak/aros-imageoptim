# ImageOptim for AROS

ImageOptim makes PNG, JPEG, GIF and SVG files smaller. It runs several compressors on each
file and keeps the smallest result, so a typical PNG or JPEG gets noticeably smaller while
the picture stays exactly the same. If you switch on lossy mode, files get much smaller and
the pictures change a little.

This is the AROS version of [ImageOptim](https://imageoptim.com) 1.9.3 for macOS. Drop
files or drawers on the window and watch the savings in the list. The same work can also
be done from the Shell and through ARexx.

![The ImageOptim window on AROS with two optimized files](docs/images/window.png)

## Download

ImageOptim runs on mainline AROS (ABIv1) on x86_64 PCs and on AROS for the Raspberry Pi.
It does not run on ABIv11 systems such as AROS One.

Install it with `apkg install imageoptim` or from PkgManager, or download the archive for
your system from the [releases](https://github.com/tomaszstaniak/aros-imageoptim/releases)
and unpack it anywhere. Keep the Tools drawer next to the program: the compressors are in
it.

## Using it

Start ImageOptim from its icon and drop pictures or whole drawers onto the window, or use
Add... to pick files. Every file gets a row with its new size and how much was saved.
Again runs the selected files once more at a higher level, which often saves a little
more. Right-click a row to open the file's drawer or to look at the picture in MultiView.

Copy puts a file's picture on the clipboard, and Copy as Data URL puts the file there as
text for a web page. Paste takes a picture from the clipboard, for example a screenshot
copied in AROS Capture, saves it as a PNG file and optimizes it. ImageOptim also remembers
the files it could not make smaller, so a drawer you add again goes quickly.

The smaller file replaces the original. AROS has no Trash, so the Mac's way back is a setting
here: with Keep originals on, the original stays next to the file as `name.bak.ext`, and
Revert to original puts it back when you do not like a lossy result. A file is replaced only after the new one has
been written in full and checked, and nothing is touched when the disk is full or the
file changed in the meantime.

By default ImageOptim removes metadata such as EXIF data, GPS positions and colour
profiles. You can keep it, choose the compressors for each format and set the quality
limits for lossy mode under Tools, Settings. Save keeps the settings for later starts,
Use only until AROS is restarted.

![The JPEG page of the settings](docs/images/settings.png)

The window follows the language chosen in Locale, with the translations of ImageOptim
for macOS: Czech, Danish, Dutch, Finnish, French, German, Italian, Norwegian, Polish,
Portuguese, Romanian, Russian, Slovak, Spanish, Swedish and Turkish.

From the Shell:

```
ImageOptim Work:Photos
ImageOptim #?.png AGAIN
ImageOptim holiday.jpg LOSSY QUALITY 75
```

The Shell command uses the settings saved in the window, and its options (LOSSY or
LOSSLESS, QUALITY, KEEPMETADATA or STRIPMETADATA and others) change them for that one
command. The ReadMe in the archive explains every option, the ARexx commands and the
differences from the Mac version.

## Building from source

See [docs/development.md](docs/development.md). The compressors are built from the
versions ImageOptim 1.9.3 uses, with the changes AROS needs kept as patches in
[patches/](patches/).

## Licence

ImageOptim is by Kornel Lesiński and contributors, under the GNU General Public License
version 2 or later; this AROS version is under the same licence. The compressors are
separate programs with their own licences (GPL, Apache, MIT, BSD-style); the Licences
drawer in each archive lists every part and where its source comes from.
