/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Saved settings: see io_prefs.h. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include "io_prefs.h"

/* defaults.plist names. ImageOptim calls OxiPNG's switch OptiPngEnabled (it
 * replaced OptiPNG under the old key). */
static const struct key {
    const char *name;
    size_t off;
    int lo, hi;
} keys[] = {
#define K(n, f, lo, hi) { n, offsetof(io_settings, f), lo, hi }
    K("LossyEnabled", lossy, 0, 1),
    K("JpegOptimMaxQuality", jpeg_max_quality, 50, 99),
    K("PngMinQuality", png_min_quality, 40, 100),
    K("GifQuality", gif_quality, 40, 100),
    K("AdvPngLevel", level, 0, 6),
    K("PngOutRemoveChunks", strip_png, 0, 1),
    K("JpegTranStripAll", strip_jpeg, 0, 1),
    K("JpegTranStripAllSetByGuetzli", strip_by_guetzli, 0, 1),
    K("PreserveDates", preserve_dates, 0, 1),
    K("KeepOriginals", keep_originals, 0, 1),   /* AROS only */
    K("ZopfliEnabled", zopfli, 0, 1),
    K("OptiPngEnabled", oxipng, 0, 1),
    K("AdvPngEnabled", advpng, 0, 1),
    K("PngCrush2Enabled", pngcrush, 0, 1),
    K("JpegOptimEnabled", jpegoptim, 0, 1),
    K("JpegTranEnabled", jpegtran, 0, 1),
    K("GifsicleEnabled", gifsicle, 0, 1),
    K("SvgcleanerEnabled", svgcleaner, 0, 1),
    K("GuetzliEnabled", guetzli, 0, 1),
    K("RunConcurrentFiles", jobs, 1, 8),
    K("RunLowPriority", low_priority, 0, 1),
    K("ShowOriginalSize", col_original, 0, 1),    /* AROS only: the window's columns */
    K("ShowOptimizedSize", col_size, 0, 1),
    K("ShowSavings", col_savings, 0, 1),
    K("ShowBestTool", col_tool, 0, 1),
#undef K
};
#define NKEYS (sizeof(keys) / sizeof(keys[0]))

static int *field(io_settings *s, const struct key *k)
{
    return (int *)((char *)s + k->off);
}

void io_prefs_clamp(io_settings *s)
{
    size_t i;
    for (i = 0; i < NKEYS; i++) {
        int *v = field(s, &keys[i]);
        if (*v < keys[i].lo) *v = keys[i].lo;
        if (*v > keys[i].hi) *v = keys[i].hi;
    }
}

int io_prefs_load(io_settings *s)
{
    char line[128];
    BPTR fh = Open((STRPTR)IO_PREFS_ENV, MODE_OLDFILE);
    io_settings t = *s;
    if (!fh)
        fh = Open((STRPTR)IO_PREFS_ENV ".old", MODE_OLDFILE);
    if (!fh)
        return 0;
    while (FGets(fh, (STRPTR)line, sizeof(line))) {
        char *eq = strchr(line, '='), *end;
        long v;
        size_t i;
        if (line[0] == '#' || !eq)
            continue;
        *eq = 0;
        v = strtol(eq + 1, &end, 10);
        if (end == eq + 1)
            continue;
        for (i = 0; i < NKEYS; i++)
            if (!strcmp(line, keys[i].name)) {
                *field(&t, &keys[i]) = (int)v;
                break;
            }
    }
    Close(fh);
    io_prefs_clamp(&t);
    *s = t;
    return 1;
}

/* Write name.new; then name becomes name.old, name.new becomes name, and
 * name.old is deleted. A failed step puts the old file back, so the previous
 * settings are never lost; a crash between the two renames leaves name.old,
 * which io_prefs_load reads. */
static int write_file(const char *name, const io_settings *s)
{
    char tmp[64], old[64], buf[64];
    BPTR fh, l;
    size_t i;
    int ok = 1, had;
    snprintf(tmp, sizeof(tmp), "%s.new", name);
    snprintf(old, sizeof(old), "%s.old", name);
    if (!(fh = Open((STRPTR)tmp, MODE_NEWFILE)))
        return 0;
    if (FPuts(fh, (STRPTR)"# ImageOptim settings (defaults.plist names)\n"))
        ok = 0;
    for (i = 0; ok && i < NKEYS; i++) {
        snprintf(buf, sizeof(buf), "%s=%d\n", keys[i].name, *field((io_settings *)s, &keys[i]));
        if (FPuts(fh, (STRPTR)buf))
            ok = 0;
    }
    if (!Close(fh))
        ok = 0;
    if (ok) {
        if ((l = Lock((STRPTR)name, SHARED_LOCK)))
            UnLock(l);
        else if (Rename((STRPTR)old, (STRPTR)name))
            l = (BPTR)1;                  /* an earlier save cut short: its old file is the current one */
        had = l != 0;
        DeleteFile((STRPTR)old);          /* a leftover beside a complete file */
        if (had && !Rename((STRPTR)name, (STRPTR)old))
            ok = 0;
        else if (!Rename((STRPTR)tmp, (STRPTR)name)) {
            LONG e = IoErr();
            if (had)
                Rename((STRPTR)old, (STRPTR)name);
            SetIoErr(e);
            ok = 0;
        } else if (had)
            DeleteFile((STRPTR)old);
    }
    if (!ok) {
        LONG e = IoErr();
        DeleteFile((STRPTR)tmp);
        SetIoErr(e);
    }
    return ok;
}

int io_prefs_save(const io_settings *s, int archive)
{
    if (!write_file(IO_PREFS_ENV, s))
        return IO_PREFS_ENV_FAILED;
    if (archive && !write_file(IO_PREFS_ENVARC, s))
        return IO_PREFS_ENVARC_FAILED;
    return IO_PREFS_OK;
}
