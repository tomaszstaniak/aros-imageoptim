/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Running one compressor as a child process. Modelled on Arca's core/helper.c
 * (LoadSeg + CreateNewProc, no Shell, exit signalled through NP_ExitCode). */
#ifndef IO_PROC_H
#define IO_PROC_H

#include <exec/types.h>
#include <dos/dos.h>

typedef struct io_proc {
    struct Process *proc;
    struct Task *parent;
    ULONG sigmask;            /* shared by all children of one queue */
    volatile int exited;
    volatile LONG rc;
} io_proc;

/* Start the program at path with the argument line args (no trailing newline
 * needed). Its output and error output go to outfile, its input is NIL:.
 * sigbit: signal sent to the calling task when the program ends.
 * low: run it one priority below the calling task (RunLowPriority).
 * 0, or -1 with the reason in err. */
int io_proc_start(io_proc *p, const char *path, const char *name, const char *args,
                  const char *outfile, BYTE sigbit, int low, char *err, int errlen);
/* Ctrl-C to the program if it still runs. */
void io_proc_poke(io_proc *p);
/* After exited is set: lets the exit hook return out of our code. */
void io_proc_reap(io_proc *p);

#endif
