/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef IO_SAVE_H
#define IO_SAVE_H

#include <exec/types.h>
#include <exec/semaphores.h>

/* io_save and io_recover with wait 0: the save lock is held by another
 * process; nothing was done, try again later. */
#define IO_SAVE_BUSY (-2)

/* Copy a file; bytes copied or -1. */
LONG io_copy_file(const char *from, const char *to);
/* CRC-32 (IEEE) and size of a file; 0, or -1 when it cannot be read. */
int io_crc_file(const char *name, ULONG *crc, LONG *size);

/* Replace path with the file result, but only when path still holds the
 * content the run started from (in_size, in_crc). Keeps path's protection
 * bits and comment, and its date when keep_date. Steps:
 *   0. journal "<path>.io-journal" written: sizes and CRCs of both files;
 *   1. result copied to "<path>.io-new" beside the original, checked, and
 *      given the original's attributes;
 *   2. original renamed to "<path>.io-old" and compared with the input;
 *      a different content (saved by another program meanwhile) is renamed
 *      back and the save refused;
 *   3. "<path>.io-new" renamed to path;
 *   4. "<path>.io-old", then the journal deleted (a failure keeps the journal).
 * Recovery and saving of all ImageOptim processes are serialised by one public
 * semaphore.
 * Existing files with the .io-new, .io-old or .io-journal name that are not
 * ours stop the save before anything is touched.
 * wait 0: IO_SAVE_BUSY when another process holds the save lock.
 * 0: saved; 1: saved, but warn says what could not be done (metadata, the
 * old copy); -1: not saved, err says why, the original is in place (or, after
 * a failure between steps 2 and 3, under .io-old with the journal, for
 * io_recover). */
int io_save(const char *path, const char *result, ULONG in_crc, LONG in_size, int keep_date, const char *backup,
            int wait, char *warn, int warnlen, char *err, int errlen);
/* backup (io_save): NULL, or the name the original is kept under instead of
 * being deleted in step 4 ("Keep originals"; ImageOptim's Job.m keeps it in the
 * Trash, or as name~bak beside the file when there is none; here name.bak.ext,
 * since "~" is a pattern character in AmigaDOS). An existing file
 * of that name stops the save before anything is touched; the journal records
 * that the original is to be kept, so recovery keeps it too. */

/* "dir/name.ext" -> "dir/name.bak.ext"; 0 when it does not fit. */
int io_backup_name(const char *path, char *out, int len);
/* 1 for a name.bak.ext name: drawer searches leave these out. */
int io_is_backup_name(const char *name);
/* Put the kept original backup back in place of path, under the save lock;
 * size >= 0: the size it was kept with, checked first. 0, -1 with err, or IO_SAVE_BUSY. */
int io_revert(const char *path, const char *backup, LONG size, int wait, char *err, int errlen);

/* The semaphore shared by all ImageOptim processes; io_save and io_recover
 * take it themselves. Returns the semaphore obtained, NULL when it cannot be
 * created (the caller must not touch files), or (void *)-1 when wait is 0 and
 * another process holds it. Unlock only what was obtained. */
struct SignalSemaphore *io_save_lock(int wait);
void io_save_unlock(struct SignalSemaphore *s);

/* Leftovers of an interrupted io_save for path, recognised only through its
 * journal and the CRCs in it; files that do not match are never touched.
 * 0: nothing to do; 1: done, note says what; -1: a state that needs the user
 * (note says which files), nothing touched; IO_SAVE_BUSY as for io_save. */
int io_recover(const char *path, int wait, char *note, int len);

#endif
