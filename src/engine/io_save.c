/* SPDX-License-Identifier: GPL-2.0-or-later */
/* See io_save.h. ImageOptim's Job.m saveResult moves the original to the
 * Trash and the result into its place, keeping permissions; AROS has no
 * Trash, so the original is kept under a second name until the result is in
 * place, and a journal beside it says which files belong to the save.
 * File names are DOS bytes as given: suffixes are appended, nothing is
 * converted. Test aids: ENV:ImageOptimTestSaveStop = 1, 2 or 3 stops after
 * that step as if the program had been interrupted (3: right after the
 * rename that puts the result in place); ENV:ImageOptimTestPauseInSave = N
 * waits N seconds inside the save, under the semaphore, after step 1. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include "io_save.h"

#define MAGIC "IMAGEOPTIM-SAVE 3"
#define MAGIC2 "IMAGEOPTIM-SAVE 2"   /* journals before "keep": read as keep 0 */
#define SEMNAME "ImageOptim.save"

/* One public semaphore for every ImageOptim process (CLI, window, ARexx
 * clients): recovery and saving run under it, so no process sees another's
 * save half done or claims names another is about to create. It is made by
 * the first process and stays for the rest of the session (other processes
 * may hold a pointer to it at any time). */
static struct SignalSemaphore *save_sem(void)
{
    static struct SignalSemaphore *sem;
    struct SignalSemaphore *s;
    if (sem)
        return sem;
    Forbid();
    s = FindSemaphore((STRPTR)SEMNAME);
    if (!s) {
        s = AllocMem(sizeof(*s) + sizeof(SEMNAME), MEMF_PUBLIC | MEMF_CLEAR);
        if (s) {
            s->ss_Link.ln_Name = (char *)(s + 1);
            strcpy(s->ss_Link.ln_Name, SEMNAME);
            s->ss_Link.ln_Pri = 0;
            AddSemaphore(s);       /* initialises it */
        }
    }
    Permit();
    return sem = s;
}

struct SignalSemaphore *io_save_lock(int wait)
{
    struct SignalSemaphore *s = save_sem();
    if (!s)
        return NULL;
    if (wait)
        ObtainSemaphore(s);
    else if (!AttemptSemaphore(s))
        return (struct SignalSemaphore *)-1;
    return s;
}

void io_save_unlock(struct SignalSemaphore *s)
{
    ReleaseSemaphore(s);
}

static void test_pause(const char *var)
{
    char v[8];
    if (GetVar((STRPTR)var, v, sizeof(v), 0) > 0)
        Delay(50 * atoi(v));
}

static ULONG crc_table[256];

static void crc_init(void)
{
    ULONG i, j, c;
    if (crc_table[1])
        return;
    for (i = 0; i < 256; i++) {
        c = i;
        for (j = 0; j < 8; j++)
            c = c & 1 ? 0xEDB88320UL ^ (c >> 1) : c >> 1;
        crc_table[i] = c;
    }
}

int io_crc_file(const char *name, ULONG *crc, LONG *size)
{
    static UBYTE buf[32768];
    BPTR f = Open((STRPTR)name, MODE_OLDFILE);
    ULONG c = 0xFFFFFFFFUL;
    LONG n, total = 0, i;
    if (!f)
        return -1;
    crc_init();
    while ((n = Read(f, buf, sizeof(buf))) > 0) {
        for (i = 0; i < n; i++)
            c = crc_table[(c ^ buf[i]) & 0xFF] ^ (c >> 8);
        total += n;
    }
    Close(f);
    if (n < 0)
        return -1;
    *crc = c ^ 0xFFFFFFFFUL;
    *size = total;
    return 0;
}

static int test_stop(int step)
{
    char v[8];
    return GetVar("ImageOptimTestSaveStop", v, sizeof(v), 0) > 0 && atoi(v) == step;
}

static int exists(const char *name)
{
    BPTR l = Lock((STRPTR)name, SHARED_LOCK);
    if (!l)
        return 0;
    UnLock(l);
    return 1;
}

static int matches(const char *name, ULONG crc, LONG size)
{
    ULONG c;
    LONG s;
    return io_crc_file(name, &c, &s) == 0 && c == crc && s == size;
}

/* Protection, comment and (when kd) date of from, set on to. 0, or -1 with what
 * failed appended to warn. */
static int copy_attrs(const char *from, LONG prot, const char *comment, const struct DateStamp *date,
                      const char *to, int kd, char *warn, int warnlen)
{
    int len = strlen(warn), bad = 0;
    (void)from;
    if (!SetProtection((STRPTR)to, prot)) {
        len += snprintf(warn + len, warnlen > len ? warnlen - len : 0, "%sprotection bits not kept", len ? ", " : "");
        bad = 1;
    }
    if (comment[0] && !SetComment((STRPTR)to, (STRPTR)comment)) {
        len += snprintf(warn + len, warnlen > len ? warnlen - len : 0, "%scomment not kept", len ? ", " : "");
        bad = 1;
    }
    if (kd && !SetFileDate((STRPTR)to, (struct DateStamp *)date)) {
        len += snprintf(warn + len, warnlen > len ? warnlen - len : 0, "%sdate not kept", len ? ", " : "");
        bad = 1;
    }
    return bad ? -1 : 0;
}

static int examine(const char *name, LONG *prot, char *comment, int clen, struct DateStamp *date)
{
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    BPTR l;
    int ok = 0;
    if (!fib)
        return -1;
    if ((l = Lock((STRPTR)name, SHARED_LOCK))) {
        if (Examine(l, fib)) {
            *prot = fib->fib_Protection;
            *date = fib->fib_Date;
            snprintf(comment, clen, "%s", fib->fib_Comment);
            ok = 1;
        }
        UnLock(l);
    }
    FreeDosObject(DOS_FIB, fib);
    return ok ? 0 : -1;
}

typedef struct names { char old[1100], nw[1100], jr[1100]; } names;

static int make_names(const char *path, names *n)
{
    return snprintf(n->old, sizeof(n->old), "%s.io-old", path) < (int)sizeof(n->old) &&
           snprintf(n->nw, sizeof(n->nw), "%s.io-new", path) < (int)sizeof(n->nw) &&
           snprintf(n->jr, sizeof(n->jr), "%s.io-journal", path) < (int)sizeof(n->jr);
}

/* The journal: 1 and its contents if the file is ours, 0 if absent, -1 if a
 * file of that name is not one of ours. */
static int read_journal(const char *name, ULONG *ocrc, LONG *osz, ULONG *rcrc, LONG *rsz, int *kd, int *keep)
{
    char buf[200];
    BPTR f = Open((STRPTR)name, MODE_OLDFILE);
    LONG n;
    unsigned long a, b, c, d;
    int k;
    if (!f)
        return exists(name) ? -1 : 0;
    n = Read(f, buf, sizeof(buf) - 1);
    Close(f);
    if (n <= 0)
        return -1;
    buf[n] = 0;
    *keep = 0;
    if (!strncmp(buf, MAGIC "\n", strlen(MAGIC) + 1)) {
        if (sscanf(buf + strlen(MAGIC) + 1, "original %lu %lx\nresult %lu %lx\nkeepdate %d\nkeep %d", &a, &b, &c,
                   &d, &k, keep) != 6)
            return -1;
    } else if (strncmp(buf, MAGIC2 "\n", strlen(MAGIC2) + 1) ||
               sscanf(buf + strlen(MAGIC2) + 1, "original %lu %lx\nresult %lu %lx\nkeepdate %d", &a, &b, &c, &d,
                      &k) != 5)
        return -1;
    *osz = (LONG)a; *ocrc = (ULONG)b; *rsz = (LONG)c; *rcrc = (ULONG)d; *kd = k;
    return 1;
}

static int write_journal(const char *name, ULONG ocrc, LONG osz, ULONG rcrc, LONG rsz, int kd, int keep)
{
    char buf[200];
    BPTR f = Open((STRPTR)name, MODE_NEWFILE);
    int len = snprintf(buf, sizeof(buf), MAGIC "\noriginal %lu %08lx\nresult %lu %08lx\nkeepdate %d\nkeep %d\n",
                       (unsigned long)osz, (unsigned long)ocrc, (unsigned long)rsz, (unsigned long)rcrc, kd, keep);
    int ok;
    if (!f)
        return -1;
    ok = Write(f, buf, len) == len;
    if (!Close(f))
        ok = 0;
    return ok ? 0 : -1;
}

/* Called with the save semaphore held. */
static int recover_locked(const char *path, char *note, int len)
{
    names n;
    ULONG ocrc, rcrc;
    LONG osz, rsz;
    int j, kd = 0, keep = 0, has_path, has_old, has_new, old_ok, new_ok, path_orig, path_res;
    char bak[1100];

    note[0] = 0;
    if (!make_names(path, &n) || !io_backup_name(path, bak, sizeof(bak)))
        return 0;
    j = read_journal(n.jr, &ocrc, &osz, &rcrc, &rsz, &kd, &keep);
    if (j == 0)
        return 0;              /* no save of ours: leftovers, if any, are not ours */
    if (j < 0) {
        snprintf(note, len, "%s is not ImageOptim's journal; nothing was touched", FilePart((STRPTR)n.jr));
        return -1;
    }
    has_path = exists(path);
    has_old = exists(n.old);
    has_new = exists(n.nw);
    old_ok = has_old && matches(n.old, ocrc, osz);
    new_ok = has_new && matches(n.nw, rcrc, rsz);
    path_orig = has_path && matches(path, ocrc, osz);
    path_res = has_path && !path_orig && matches(path, rcrc, rsz);
    if ((has_old && !old_ok) || (has_new && !new_ok) || (has_path && !path_orig && !path_res)) {
        snprintf(note, len, "An interrupted save left files that changed since; nothing was touched "
                 "(see .io-old, .io-new, .io-journal)");
        return -1;
    }
    /* The journal goes last, and only when every other leftover went: a failed
     * delete leaves it for the next attempt. */
    if (path_orig && !has_old) {
        /* Stopped after step 0 or 1: the original never moved. */
        if (has_new && !DeleteFile((STRPTR)n.nw)) {
            snprintf(note, len, "Cannot delete %s left by an interrupted save", FilePart((STRPTR)n.nw));
            return -1;
        }
        if (!DeleteFile((STRPTR)n.jr)) {
            snprintf(note, len, "Cannot delete %s", FilePart((STRPTR)n.jr));
            return -1;
        }
        snprintf(note, len, "Removed an unfinished result of an interrupted save");
        return 1;
    }
    if (!has_path && old_ok) {
        /* Stopped after step 2: the original back in its place. */
        if (!Rename((STRPTR)n.old, (STRPTR)path)) {
            snprintf(note, len, "Cannot rename the original back from %s", FilePart((STRPTR)n.old));
            return -1;
        }
        if (has_new && !DeleteFile((STRPTR)n.nw)) {
            snprintf(note, len, "Restored the original, but cannot delete %s", FilePart((STRPTR)n.nw));
            return -1;
        }
        if (!DeleteFile((STRPTR)n.jr)) {
            snprintf(note, len, "Restored the original, but cannot delete %s", FilePart((STRPTR)n.jr));
            return -1;
        }
        snprintf(note, len, "Restored the original left by an interrupted save");
        return 1;
    }
    if (path_res && !has_new) {
        /* Stopped after step 3: the result is in place. Its attributes were set
         * before the rename; set them again from the original before that copy
         * goes, in case the rename did not carry them. */
        if (has_old) {
            LONG prot;
            char comment[80], warn[120] = "";
            struct DateStamp date;
            if (examine(n.old, &prot, comment, sizeof(comment), &date) < 0 ||
                copy_attrs(n.old, prot, comment, &date, path, kd, warn, sizeof(warn)) < 0) {
                snprintf(note, len, "Cannot give the file its original attributes (%s); the original is in %s",
                         warn[0] ? warn : "cannot read them", FilePart((STRPTR)n.old));
                return -1;
            }
            if (keep) {
                /* The original was to be kept: it becomes name.bak.ext. */
                if (exists(bak)) {
                    snprintf(note, len, "The optimized file is in place; the original is in %s because %s exists",
                             FilePart((STRPTR)n.old), FilePart((STRPTR)bak));
                    return -1;
                }
                if (!Rename((STRPTR)n.old, (STRPTR)bak)) {
                    snprintf(note, len, "The optimized file is in place, but %s cannot be renamed to %s",
                             FilePart((STRPTR)n.old), FilePart((STRPTR)bak));
                    return -1;
                }
            } else if (!DeleteFile((STRPTR)n.old)) {
                snprintf(note, len, "The optimized file is in place, but %s cannot be deleted", FilePart((STRPTR)n.old));
                return -1;
            }
        }
        if (!DeleteFile((STRPTR)n.jr)) {
            snprintf(note, len, "Cannot delete %s", FilePart((STRPTR)n.jr));
            return -1;
        }
        snprintf(note, len, "Finished the cleanup of an interrupted save");
        return 1;
    }
    if (!has_path && !has_old && !has_new) {
        if (!DeleteFile((STRPTR)n.jr)) {
            snprintf(note, len, "Cannot delete %s", FilePart((STRPTR)n.jr));
            return -1;
        }
        return 0;
    }
    snprintf(note, len, "An interrupted save left an unclear state; nothing was touched "
             "(see .io-old, .io-new, .io-journal)");
    return -1;
}

int io_recover(const char *path, int wait, char *note, int len)
{
    struct SignalSemaphore *s = io_save_lock(wait);
    int r;
    if (s == (struct SignalSemaphore *)-1)
        return IO_SAVE_BUSY;
    if (!s) {
        snprintf(note, len, "Cannot create the save lock (out of memory); nothing was touched");
        return -1;
    }
    r = recover_locked(path, note, len);
    io_save_unlock(s);
    return r;
}


/* DeleteFile that waits up to about 2 s while the object is in use. Another
 * program can hold the old copy for a moment just after the rename, for
 * example while it looks at the new name in an open drawer (seen once after
 * a Dockbar drop); giving up at once left name.io-old beside a saved result. */
static int delete_soon(const char *name)
{
    int i;
    for (i = 0; i < 40; i++) {
        if (DeleteFile((STRPTR)name))
            return 1;
        if (IoErr() != ERROR_OBJECT_IN_USE)
            return 0;
        Delay(3);
    }
    return 0;
}

static int save_locked(const char *path, const char *result, ULONG in_crc, LONG in_size, int keep_date,
                       const char *backup, char *warn, int warnlen, char *err, int errlen)
{
    names n;
    LONG prot, got, rsz;
    ULONG rcrc;
    struct DateStamp date;
    char comment[80];
    int wl;

    warn[0] = 0;
    if (!make_names(path, &n)) {
        snprintf(err, errlen, "name too long");
        return -1;
    }
    if (exists(n.old) || exists(n.nw) || exists(n.jr)) {
        snprintf(err, errlen, "a file named %s, .io-new or .io-journal is in the way; nothing was changed",
                 FilePart((STRPTR)n.old));
        return -1;
    }
    if (backup && exists(backup)) {
        snprintf(err, errlen, "%s already exists, so the original could not be kept; nothing was changed",
                 FilePart((STRPTR)backup));
        return -1;
    }
    if (examine(path, &prot, comment, sizeof(comment), &date) < 0) {
        snprintf(err, errlen, "the original is gone");
        return -1;
    }
    if (io_crc_file(result, &rcrc, &rsz) < 0 || rsz < 30) {
        snprintf(err, errlen, "the result cannot be read back");
        return -1;
    }
    /* 0: the journal, before any file of ours exists beside the original. */
    if (write_journal(n.jr, in_crc, in_size, rcrc, rsz, keep_date, backup != NULL) < 0) {
        DeleteFile((STRPTR)n.jr);
        snprintf(err, errlen, "cannot write next to the file (drawer write-protected or full?)");
        return -1;
    }
    /* 1: the result next to the original, checked, with the original's
     * attributes: the rename in step 3 then puts bytes and attributes in
     * place at once. */
    got = io_copy_file(result, n.nw);
    if (got != rsz || !matches(n.nw, rcrc, rsz)) {
        DeleteFile((STRPTR)n.nw);
        DeleteFile((STRPTR)n.jr);
        snprintf(err, errlen, got < 0 ? "cannot write next to the file (drawer write-protected or full?)"
                                      : "the written copy does not match the result");
        return -1;
    }
    copy_attrs(path, prot, comment, &date, n.nw, keep_date, warn, warnlen);
    if (test_stop(1)) {
        snprintf(err, errlen, "test stop after step 1");
        return -1;
    }
    test_pause("ImageOptimTestPauseInSave");
    /* 2: the original out of the way, then checked against the input. */
    if (!Rename((STRPTR)path, (STRPTR)n.old)) {
        DeleteFile((STRPTR)n.nw);
        DeleteFile((STRPTR)n.jr);
        snprintf(err, errlen, "cannot rename the original (file in use or protected?)");
        return -1;
    }
    if (!matches(n.old, in_crc, in_size)) {
        if (Rename((STRPTR)n.old, (STRPTR)path)) {
            DeleteFile((STRPTR)n.nw);
            DeleteFile((STRPTR)n.jr);
            snprintf(err, errlen, "the file was changed by another program during the optimization; it was not replaced");
        } else
            snprintf(err, errlen, "the file was changed during the optimization and cannot be renamed back from .io-old");
        return -1;
    }
    if (test_stop(2)) {
        snprintf(err, errlen, "test stop after step 2");
        return -1;
    }
    /* 3: the result in its place. */
    if (!Rename((STRPTR)n.nw, (STRPTR)path)) {
        if (!exists(path) && Rename((STRPTR)n.old, (STRPTR)path)) {
            DeleteFile((STRPTR)n.nw);
            DeleteFile((STRPTR)n.jr);
            snprintf(err, errlen, "cannot rename the result into place");
        } else
            snprintf(err, errlen, "cannot rename the result into place; the original is in .io-old");
        return -1;
    }
    if (test_stop(3)) {
        snprintf(err, errlen, "test stop after step 3");
        return -1;
    }
    /* 4: the old copy (deleted, or kept as name.bak.ext), then the journal.
     * A failure leaves the journal, so the next run can finish the cleanup;
     * the result is saved either way. */
    wl = strlen(warn);
    if (backup && !Rename((STRPTR)n.old, (STRPTR)backup))
        snprintf(warn + wl, warnlen > wl ? warnlen - wl : 0, "%sthe original could not be renamed to %s; it is in %s",
                 wl ? ", " : "", FilePart((STRPTR)backup), FilePart((STRPTR)n.old));
    else if (!backup && !delete_soon(n.old))
        snprintf(warn + wl, warnlen > wl ? warnlen - wl : 0, "%sthe original is still in %s", wl ? ", " : "",
                 FilePart((STRPTR)n.old));
    else if (!delete_soon(n.jr))
        snprintf(warn + wl, warnlen > wl ? warnlen - wl : 0, "%s%s is left", wl ? ", " : "",
                 FilePart((STRPTR)n.jr));
    return warn[0] ? 1 : 0;
}

int io_save(const char *path, const char *result, ULONG in_crc, LONG in_size, int keep_date, const char *backup,
            int wait, char *warn, int warnlen, char *err, int errlen)
{
    struct SignalSemaphore *s = io_save_lock(wait);
    int r;
    warn[0] = 0;
    if (s == (struct SignalSemaphore *)-1)
        return IO_SAVE_BUSY;
    if (!s) {
        snprintf(err, errlen, "cannot create the save lock (out of memory); nothing was changed");
        return -1;
    }
    r = save_locked(path, result, in_crc, in_size, keep_date, backup, warn, warnlen, err, errlen);
    io_save_unlock(s);
    return r;
}

/* name.bak.ext: ImageOptim's "name~bak.ext" with a dot, because "~" is the
 * NOT of AmigaDOS patterns (a Shell command would take the name for a pattern). */
int io_backup_name(const char *path, char *out, int len)
{
    const char *file = (const char *)FilePart((STRPTR)path), *dot = strrchr(file, '.');
    int stem = dot && dot > file ? (int)(dot - path) : (int)strlen(path);
    return snprintf(out, len, "%.*s.bak%s", stem, path, dot && dot > file ? dot : "") < len;
}

int io_is_backup_name(const char *name)
{
    const char *file = (const char *)FilePart((STRPTR)name), *dot = strrchr(file, '.');
    int n = dot && dot > file ? (int)(dot - file) : (int)strlen(file);
    return n >= 5 && !strncasecmp(file + n - 4, ".bak", 4);
}

int io_revert(const char *path, const char *backup, LONG size, int wait, char *err, int errlen)
{
    struct SignalSemaphore *s = io_save_lock(wait);
    char tmp[1100];
    ULONG crc;
    LONG got;
    int r = -1;
    if (s == (struct SignalSemaphore *)-1)
        return IO_SAVE_BUSY;
    if (!s) {
        snprintf(err, errlen, "cannot create the save lock (out of memory); nothing was changed");
        return -1;
    }
    if (snprintf(tmp, sizeof(tmp), "%s.io-revert", path) >= (int)sizeof(tmp))
        snprintf(err, errlen, "name too long");
    else if (io_crc_file(backup, &crc, &got) < 0)
        snprintf(err, errlen, "%s is gone", FilePart((STRPTR)backup));
    else if (size >= 0 && got != size)
        snprintf(err, errlen, "%s is not the kept original (its size changed); nothing was changed",
                 FilePart((STRPTR)backup));
    else if (exists(tmp))
        snprintf(err, errlen, "a file named %s is in the way; nothing was changed", FilePart((STRPTR)tmp));
    else if (exists(path) && !Rename((STRPTR)path, (STRPTR)tmp))
        snprintf(err, errlen, "cannot rename the optimized file (in use or protected?)");
    else if (!Rename((STRPTR)backup, (STRPTR)path)) {
        Rename((STRPTR)tmp, (STRPTR)path);
        snprintf(err, errlen, "cannot rename %s back", FilePart((STRPTR)backup));
    } else {
        DeleteFile((STRPTR)tmp);
        r = 0;
    }
    io_save_unlock(s);
    return r;
}
