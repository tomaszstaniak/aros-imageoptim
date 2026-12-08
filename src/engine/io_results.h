/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Files known to be optimal: ImageOptim's ResultsDb. A file that no tool could
 * make smaller is remembered by its content (CRC-32 and size) and by the
 * settings of the run (a hash of the planned steps and their parameters); the
 * same content with the same settings is not run through the tools again.
 * Again uses a higher level, so its hash differs and it runs.
 *
 * The records are kept in ENVARC:ImageOptim.results (12 bytes each, at most
 * IO_RESULTS_MAX; the older half is dropped when it is full), shared by the
 * window and the command line. Deleting the file forgets them all. Errors are
 * ignored: the file only saves time. */
#ifndef IO_RESULTS_H
#define IO_RESULTS_H

#include <exec/types.h>

#define IO_RESULTS_FILE "ENVARC:ImageOptim.results"
#define IO_RESULTS_MAX 2048

/* 1 when this content with these settings was found optimal before. */
int io_results_known(ULONG crc, LONG size, ULONG settings);
/* Remember that this content with these settings is optimal. */
void io_results_add(ULONG crc, LONG size, ULONG settings);
void io_results_free(void);

/* FNV-1a, for the settings hash. */
ULONG io_hash(ULONG h, const void *data, int len);
#define IO_HASH_START 2166136261UL

#endif
