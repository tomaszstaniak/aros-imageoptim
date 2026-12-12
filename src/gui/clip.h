/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The clipboard (unit 0) for the window's Copy, Copy as Data URL and Paste.
 * Pictures travel as 24-bit ILBM, the form AROS Capture and the picture
 * datatype use; text as FTXT. */
#ifndef IO_CLIP_H
#define IO_CLIP_H

enum clip_error {
    CLIP_OK = 0,
    CLIP_E_CLIP,        /* the clipboard could not be opened or written */
    CLIP_E_NODT,        /* no datatype reads the picture */
    CLIP_E_MEM,         /* not enough memory */
    CLIP_E_WRITE,       /* the PNG file could not be written (IoErr() says why) */
    CLIP_E_EMPTY,       /* the clipboard holds neither a picture nor text */
    CLIP_E_KEPT         /* not saved, and the original could not be put back:
                           it is under clip_kept_name() (IoErr() says why) */
};

enum clip_kind { CLIP_NONE, CLIP_TEXT, CLIP_PICTURE };

/* What the clipboard holds now. */
enum clip_kind clip_kind(void);
/* Its text (FTXT CHRS chunks, joined), malloc'ed; NULL when there is none. */
char *clip_get_text(void);
/* Put text on the clipboard as FTXT. */
int clip_put_text(const char *text, long len);
/* The picture in a file (any format a datatype reads) on the clipboard as a
 * 24-bit ILBM; transparent parts are put on white. */
int clip_put_picture_file(const char *path);
/* The picture on the clipboard written to dest as a PNG file (RGB, or RGBA
 * when the picture has an alpha channel). An existing dest is replaced only
 * after the new file is written in full (dest.iopaste, then renamed); on an
 * error it stays as it was. The helper names are always free ones (.iopaste1
 * and so on when the plain name is taken). */
int clip_get_picture_png(const char *dest);
/* After CLIP_E_KEPT: the name the original is under. */
const char *clip_kept_name(void);

#endif
