/* SPDX-License-Identifier: GPL-2.0-or-later */
/* See clip.h. Pictures are read through the datatypes (a file, or the
 * clipboard with DTST_CLIPBOARD) as RGBA pixels (PDTM_READPIXELARRAY);
 * a pasted picture is written as a plain PNG with zlib, which the compressors
 * then make small. The ILBM writer follows AROS Capture's (src/clip.c): deep
 * ILBM, planes 0-7 red, 8-15 green, 16-23 blue, uncompressed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/memory.h>
#include <libraries/iffparse.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/iffparse.h>
#include <proto/datatypes.h>
#include <zlib.h>
#include "clip.h"

#define ID_ILBM MAKE_ID('I','L','B','M')
#define ID_BMHD MAKE_ID('B','M','H','D')
#define ID_BODY MAKE_ID('B','O','D','Y')
#define ID_FTXT MAKE_ID('F','T','X','T')
#define ID_CHRS MAKE_ID('C','H','R','S')

struct Library *IFFParseBase;
struct Library *DataTypesBase;

#ifdef CLIP_TEST
int clip_test_fail;        /* tests: 1 the PNG write fails, 2 moving it in place fails,
                              3 that and putting the original back fail */
#define TEST_FAIL(n) (clip_test_fail == (n))
#else
#define TEST_FAIL(n) 0
#endif

static struct IFFHandle *open_clip(LONG mode)
{
    struct IFFHandle *iff;
    if (!(IFFParseBase = OpenLibrary((STRPTR)"iffparse.library", 39)))
        return NULL;
    if ((iff = AllocIFF())) {
        if ((iff->iff_Stream = (IPTR)OpenClipboard(0))) {
            InitIFFasClip(iff);
            if (OpenIFF(iff, mode) == 0)
                return iff;
            CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
        }
        FreeIFF(iff);
    }
    CloseLibrary(IFFParseBase);
    IFFParseBase = NULL;
    return NULL;
}

static void close_clip(struct IFFHandle *iff)
{
    CloseIFF(iff);
    CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
    FreeIFF(iff);
    CloseLibrary(IFFParseBase);
    IFFParseBase = NULL;
}

enum clip_kind clip_kind(void)
{
    struct IFFHandle *iff = open_clip(IFFF_READ);
    enum clip_kind k = CLIP_NONE;
    struct ContextNode *cn;
    if (!iff)
        return CLIP_NONE;
    if (ParseIFF(iff, IFFPARSE_RAWSTEP) == 0 && (cn = CurrentChunk(iff)) && cn->cn_ID == ID_FORM)
        k = cn->cn_Type == ID_FTXT ? CLIP_TEXT : cn->cn_Type == ID_ILBM ? CLIP_PICTURE : CLIP_NONE;
    close_clip(iff);
    return k;
}

char *clip_get_text(void)
{
    struct IFFHandle *iff = open_clip(IFFF_READ);
    char *text = NULL;
    long len = 0;
    if (!iff)
        return NULL;
    if (StopChunk(iff, ID_FTXT, ID_CHRS) == 0) {
        while (ParseIFF(iff, IFFPARSE_SCAN) == 0) {
            struct ContextNode *cn = CurrentChunk(iff);
            char *t;
            if (!cn || cn->cn_Size <= 0 || cn->cn_Size > 1024 * 1024)
                continue;
            if (!(t = realloc(text, len + cn->cn_Size + 2)))
                break;
            text = t;
            if (len)
                text[len++] = '\n';
            if (ReadChunkBytes(iff, text + len, cn->cn_Size) == cn->cn_Size)
                len += cn->cn_Size;
            text[len] = 0;
        }
    }
    close_clip(iff);
    return text;
}

int clip_put_text(const char *text, long len)
{
    struct IFFHandle *iff = open_clip(IFFF_WRITE);
    int ok;
    if (!iff)
        return CLIP_E_CLIP;
    ok = PushChunk(iff, ID_FTXT, ID_FORM, IFFSIZE_UNKNOWN) == 0 &&
         PushChunk(iff, 0, ID_CHRS, len) == 0 &&
         WriteChunkBytes(iff, (APTR)text, len) == len &&
         PopChunk(iff) == 0 && PopChunk(iff) == 0;
    close_clip(iff);
    return ok ? CLIP_OK : CLIP_E_CLIP;
}

/* The picture of a file (name) or of the clipboard (name NULL) as w*h RGBA
 * pixels, malloc'ed. */
static UBYTE *read_rgba(const char *name, LONG *w, LONG *h, int *err)
{
    Object *o;
    struct BitMapHeader *bmh = NULL;
    UBYTE *px = NULL;
    *err = CLIP_E_NODT;
    if (!(DataTypesBase = OpenLibrary((STRPTR)"datatypes.library", 39)))
        return NULL;
    if (name)
        o = NewDTObject((APTR)name, DTA_GroupID, GID_PICTURE, PDTA_DestMode, PMODE_V43, PDTA_Remap, FALSE,
                        TAG_DONE);
    else
        o = NewDTObject((APTR)0, DTA_SourceType, DTST_CLIPBOARD, DTA_GroupID, GID_PICTURE,
                        PDTA_DestMode, PMODE_V43, PDTA_Remap, FALSE, TAG_DONE);
    if (o) {
        GetDTAttrs(o, PDTA_BitMapHeader, (IPTR)&bmh, TAG_DONE);
        if (bmh && bmh->bmh_Width > 0 && bmh->bmh_Height > 0) {
            *w = bmh->bmh_Width;
            *h = bmh->bmh_Height;
            if (!(px = malloc((size_t)*w * (size_t)*h * 4)))
                *err = CLIP_E_MEM;
            else if (!DoMethod(o, PDTM_READPIXELARRAY, (IPTR)px, PBPAFMT_RGBA, (IPTR)(*w * 4), 0, 0,
                               (IPTR)*w, (IPTR)*h)) {
                free(px);
                px = NULL;
            } else
                *err = CLIP_OK;
        }
        DisposeDTObject(o);
    }
    CloseLibrary(DataTypesBase);
    DataTypesBase = NULL;
    return px;
}

static void put_be16(UBYTE *p, UWORD v)
{
    p[0] = (UBYTE)(v >> 8);
    p[1] = (UBYTE)v;
}

static void put_be32(UBYTE *p, ULONG v)
{
    p[0] = (UBYTE)(v >> 24);
    p[1] = (UBYTE)(v >> 16);
    p[2] = (UBYTE)(v >> 8);
    p[3] = (UBYTE)v;
}

int clip_put_picture_file(const char *path)
{
    struct IFFHandle *iff;
    UBYTE bmhd[20], *row, *px;
    LONG w, h, y;
    ULONG rowbytes;
    int err, ok = 0;

    if (!(px = read_rgba(path, &w, &h, &err)))
        return err;
    if (w > 65535 || h > 65535) {
        free(px);
        return CLIP_E_MEM;
    }
    rowbytes = ((ULONG)(w + 15) / 16) * 2;
    if (!(row = AllocVec(rowbytes * 24, MEMF_ANY))) {
        free(px);
        return CLIP_E_MEM;
    }
    if (!(iff = open_clip(IFFF_WRITE))) {
        FreeVec(row);
        free(px);
        return CLIP_E_CLIP;
    }
    memset(bmhd, 0, sizeof(bmhd));
    put_be16(bmhd, (UWORD)w);
    put_be16(bmhd + 2, (UWORD)h);
    bmhd[8] = 24;              /* planes; no masking, no compression */
    bmhd[14] = bmhd[15] = 1;   /* aspect 1:1 */
    put_be16(bmhd + 16, (UWORD)w);
    put_be16(bmhd + 18, (UWORD)h);
    if (PushChunk(iff, ID_ILBM, ID_FORM, IFFSIZE_UNKNOWN) == 0 &&
        PushChunk(iff, 0, ID_BMHD, sizeof(bmhd)) == 0 &&
        WriteChunkBytes(iff, bmhd, sizeof(bmhd)) == sizeof(bmhd) &&
        PopChunk(iff) == 0 &&
        PushChunk(iff, 0, ID_BODY, IFFSIZE_UNKNOWN) == 0) {
        ok = 1;
        for (y = 0; y < h && ok; y++) {
            const UBYTE *s = px + (size_t)y * w * 4;
            LONG x;
            int plane;
            memset(row, 0, rowbytes * 24);
            for (x = 0; x < w; x++) {
                UBYTE bit = (UBYTE)(0x80 >> (x & 7)), c[3];
                ULONG off = (ULONG)x >> 3;
                unsigned a = s[x * 4 + 3], k;
                for (k = 0; k < 3; k++)   /* on white */
                    c[k] = (UBYTE)((s[x * 4 + k] * a + 255 * (255 - a) + 127) / 255);
                for (plane = 0; plane < 24; plane++)
                    if (c[plane / 8] & (1 << (plane & 7)))
                        row[plane * rowbytes + off] |= bit;
            }
            ok = WriteChunkBytes(iff, row, rowbytes * 24) == (LONG)(rowbytes * 24);
        }
        ok = ok && PopChunk(iff) == 0 && PopChunk(iff) == 0;
    }
    close_clip(iff);
    FreeVec(row);
    free(px);
    return ok ? CLIP_OK : CLIP_E_CLIP;
}

static int chunk(BPTR fh, const char *type, const UBYTE *data, ULONG len)
{
    UBYTE head[8], tail[4];
    uLong crc = crc32(0L, (const Bytef *)type, 4);
    if (len)
        crc = crc32(crc, data, len);
    put_be32(head, len);
    memcpy(head + 4, type, 4);
    put_be32(tail, (ULONG)crc);
    return Write(fh, head, 8) == 8 && (!len || Write(fh, (APTR)data, len) == (LONG)len) && Write(fh, tail, 4) == 4;
}

/* Paste: where the original was left when putting it back failed. */
static char clip_kept[512];

static int name_free(const char *name)
{
    BPTR l = Lock((STRPTR)name, SHARED_LOCK);
    if (l) {
        UnLock(l);
        return 0;
    }
    return IoErr() == ERROR_OBJECT_NOT_FOUND;
}

/* out = dest + suffix, or dest + suffix + 1..9 when that name is taken. */
static int free_name(char *out, const char *dest, const char *suffix)
{
    int i;
    sprintf(out, "%s%s", dest, suffix);
    for (i = 1; !name_free(out); i++) {
        if (i > 9)
            return 0;
        sprintf(out, "%s%s%d", dest, suffix, i);
    }
    return 1;
}

/* Another program may hold a file for a moment; try for about 2 seconds. */
static int rename_soon(const char *from, const char *to)
{
    int i;
    for (i = 0; i < 40; i++) {
        if (!TEST_FAIL(3) && Rename((STRPTR)from, (STRPTR)to))
            return 1;
        if (!TEST_FAIL(3) && IoErr() != ERROR_OBJECT_IN_USE)
            return 0;
        Delay(3);
    }
    return 0;
}

static void delete_soon(const char *name)
{
    int i;
    for (i = 0; i < 40; i++) {
        if (DeleteFile((STRPTR)name) || IoErr() != ERROR_OBJECT_IN_USE)
            return;
        Delay(3);
    }
}

int clip_get_picture_png(const char *dest)
{
    static const UBYTE sig[8] = { 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a };
    UBYTE ihdr[13], *px, *raw, *z;
    LONG w, h, y, x;
    int err, alpha = 0, ch, ok;
    size_t rawlen;
    uLongf zlen;
    BPTR fh;
    char *tmp, *old;
    LONG e;

    if (!(px = read_rgba(NULL, &w, &h, &err)))
        return err == CLIP_E_NODT ? CLIP_E_EMPTY : err;
    for (y = 0; y < w * h && !alpha; y++)
        alpha = px[y * 4 + 3] != 255;
    ch = alpha ? 4 : 3;
    rawlen = (size_t)h * (1 + (size_t)w * ch);
    zlen = compressBound(rawlen);
    raw = malloc(rawlen);
    z = malloc(zlen);
    if (!raw || !z) {
        free(raw);
        free(z);
        free(px);
        return CLIP_E_MEM;
    }
    for (y = 0; y < h; y++) {
        UBYTE *r = raw + (size_t)y * (1 + (size_t)w * ch);
        const UBYTE *s = px + (size_t)y * w * 4;
        *r++ = 0;                                   /* filter: none */
        for (x = 0; x < w; x++, s += 4) {
            memcpy(r, s, ch);
            r += ch;
        }
    }
    free(px);
    ok = compress2(z, &zlen, raw, rawlen, 6) == Z_OK;
    free(raw);
    if (!ok) {
        free(z);
        return CLIP_E_MEM;
    }
    put_be32(ihdr, (ULONG)w);
    put_be32(ihdr + 4, (ULONG)h);
    ihdr[8] = 8;                                    /* bit depth */
    ihdr[9] = alpha ? 6 : 2;                        /* RGBA or RGB */
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    /* The PNG goes to a file beside dest first; an existing dest is
     * replaced only once that file is written and closed, so a full disk or
     * a write error leaves it as it was. Both helper names are chosen free:
     * a file someone else left as dest.iopaste or dest.ioold is never
     * opened, truncated or deleted. */
    tmp = malloc(strlen(dest) + 16);
    old = malloc(strlen(dest) + 16);
    if (!tmp || !old || !free_name(tmp, dest, ".iopaste") || !free_name(old, dest, ".ioold")) {
        int mem = !tmp || !old;
        free(tmp);
        free(old);
        free(z);
        SetIoErr(mem ? ERROR_NO_FREE_STORE : ERROR_OBJECT_EXISTS);
        return mem ? CLIP_E_MEM : CLIP_E_WRITE;
    }
    if (!(fh = Open((STRPTR)tmp, MODE_NEWFILE))) {
        e = IoErr();
        free(tmp);
        free(old);
        free(z);
        SetIoErr(e);
        return CLIP_E_WRITE;
    }
    ok = Write(fh, (APTR)sig, 8) == 8 && chunk(fh, "IHDR", ihdr, 13) && chunk(fh, "IDAT", z, zlen) &&
         chunk(fh, "IEND", NULL, 0) && !TEST_FAIL(1);
    if (!ok && TEST_FAIL(1))
        SetIoErr(ERROR_DISK_FULL);
    e = IoErr();
    free(z);
    if (!Close(fh) && ok) {
        ok = 0;
        e = IoErr();
    }
    if (ok) {
        BPTR l = Lock((STRPTR)dest, SHARED_LOCK);
        int had = l != 0;
        if (l)
            UnLock(l);
        if (had && !Rename((STRPTR)dest, (STRPTR)old)) {
            ok = 0;
            e = IoErr();
        } else if (TEST_FAIL(2) || TEST_FAIL(3) || !Rename((STRPTR)tmp, (STRPTR)dest)) {
            ok = 0;
            e = TEST_FAIL(2) || TEST_FAIL(3) ? ERROR_OBJECT_IN_USE : IoErr();
            if (had && !rename_soon(old, dest)) {
                /* The original stays under the helper name; say where. */
                snprintf(clip_kept, sizeof(clip_kept), "%s", old);
                DeleteFile((STRPTR)tmp);
                free(tmp);
                free(old);
                SetIoErr(e);
                return CLIP_E_KEPT;
            }
        } else if (had)
            delete_soon(old);
    }
    if (!ok)
        DeleteFile((STRPTR)tmp);
    free(tmp);
    free(old);
    if (!ok) {
        SetIoErr(e);
        return CLIP_E_WRITE;
    }
    return CLIP_OK;
}

const char *clip_kept_name(void)
{
    return clip_kept;
}
