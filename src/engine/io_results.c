/* SPDX-License-Identifier: GPL-2.0-or-later */
/* See io_results.h. File: "IORS", a version byte and three zero bytes, then
 * records of CRC, size and settings hash, each 4 bytes big-endian. The list is
 * read again when the file's size changed since it was read (another
 * ImageOptim added records). */
#include <stdlib.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include "io_results.h"

#define REC 12
static const UBYTE magic[8] = { 'I', 'O', 'R', 'S', 1, 0, 0, 0 };

static UBYTE *recs;        /* n records */
static LONG n, loaded_size = -1;

ULONG io_hash(ULONG h, const void *data, int len)
{
    const UBYTE *p = data;
    while (len-- > 0) {
        h ^= *p++;
        h *= 16777619UL;
    }
    return h;
}

static LONG disk_size(void)
{
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    BPTR l;
    LONG s = -1;
    if (!fib)
        return -1;
    if ((l = Lock((STRPTR)IO_RESULTS_FILE, SHARED_LOCK))) {
        if (Examine(l, fib) && fib->fib_DirEntryType < 0)
            s = fib->fib_Size;
        UnLock(l);
    }
    FreeDosObject(DOS_FIB, fib);
    return s;
}

static void load(void)
{
    LONG size = disk_size(), want;
    BPTR fh;
    UBYTE head[8];
    if (size == loaded_size)
        return;
    free(recs);
    recs = NULL;
    n = 0;
    loaded_size = size;
    if (size < (LONG)sizeof(magic) || !(fh = Open((STRPTR)IO_RESULTS_FILE, MODE_OLDFILE)))
        return;
    want = (size - (LONG)sizeof(magic)) / REC;
    if (Read(fh, head, sizeof(head)) == sizeof(head) && !memcmp(head, magic, sizeof(magic)) && want > 0 &&
        (recs = malloc((size_t)want * REC))) {
        LONG got = Read(fh, recs, want * REC);
        n = got > 0 ? got / REC : 0;
    }
    Close(fh);
}

static void put32(UBYTE *p, ULONG v)
{
    p[0] = (UBYTE)(v >> 24);
    p[1] = (UBYTE)(v >> 16);
    p[2] = (UBYTE)(v >> 8);
    p[3] = (UBYTE)v;
}

static void make(UBYTE *r, ULONG crc, LONG size, ULONG settings)
{
    put32(r, crc);
    put32(r + 4, (ULONG)size);
    put32(r + 8, settings);
}

int io_results_known(ULONG crc, LONG size, ULONG settings)
{
    UBYTE r[REC];
    LONG i;
    load();
    make(r, crc, size, settings);
    for (i = n - 1; i >= 0; i--)
        if (!memcmp(recs + i * REC, r, REC))
            return 1;
    return 0;
}

/* The whole list (the newest keep records of it, plus r) written anew. */
static void rewrite(const UBYTE *r, LONG keep)
{
    BPTR fh = Open((STRPTR)IO_RESULTS_FILE ".new", MODE_NEWFILE);
    int ok;
    if (keep > n)
        keep = n;
    if (!fh)
        return;
    ok = Write(fh, (APTR)magic, sizeof(magic)) == sizeof(magic) &&
         (keep == 0 || Write(fh, recs + (n - keep) * REC, keep * REC) == keep * REC) &&
         Write(fh, (APTR)r, REC) == REC;
    if (!Close(fh))
        ok = 0;
    if (ok) {
        DeleteFile((STRPTR)IO_RESULTS_FILE);
        ok = Rename((STRPTR)IO_RESULTS_FILE ".new", (STRPTR)IO_RESULTS_FILE) != 0;
    }
    if (!ok)
        DeleteFile((STRPTR)IO_RESULTS_FILE ".new");
}

void io_results_add(ULONG crc, LONG size, ULONG settings)
{
    UBYTE r[REC];
    BPTR fh;
    if (io_results_known(crc, size, settings))
        return;
    make(r, crc, size, settings);
    if (loaded_size < (LONG)sizeof(magic) || n == 0)
        rewrite(r, 0);
    else if (n >= IO_RESULTS_MAX)
        rewrite(r, IO_RESULTS_MAX / 2);
    else {
        /* one record at the end: a reader sees it whole or not at all.
         * MODE_READWRITE: fat-handler refuses writes to a MODE_OLDFILE
         * handle. When the record cannot be added, the file is written anew. */
        int ok = 0;
        if ((fh = Open((STRPTR)IO_RESULTS_FILE, MODE_READWRITE))) {
            ok = Seek(fh, 0, OFFSET_END) >= 0 && Write(fh, r, REC) == REC;
            if (!Close(fh))
                ok = 0;
        }
        if (!ok)
            rewrite(r, n);
    }
    loaded_size = -2;          /* read again at the next lookup */
}

void io_results_free(void)
{
    free(recs);
    recs = NULL;
    n = 0;
    loaded_size = -1;
}
