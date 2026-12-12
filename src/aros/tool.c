/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Linked into every ImageOptim tool (scripts/abi.sh).
 *
 * Minimum stack. A Shell gives a program 40,960 bytes unless Stack raised it;
 * pngquant's quantizer overran that ("Stack extends out of range", mainline
 * x86_64, pool v1-1, 2026-12-04). Mainline start-up code honours __stack since
 * AROS PR #2150 (merged 2026-11-08): when the caller's stack is smaller it runs
 * the program on a new stack of this size on the same task.
 *
 * Stop. ImageOptim stops a compressor by sending Ctrl-C to its process
 * (src/engine/io_proc.c). The compressors do not look at it while they
 * compute, so the AROS patches call these functions from their long loops:
 *   aros_break_init()     remembers the main task (a constructor; programs
 *                         whose start-up does not run it call it from main);
 *   aros_break_pending()  nonzero when the main task got Ctrl-C; safe from
 *                         any thread (a thread is a task of its own);
 *   aros_exit_on_break()  exit(RETURN_WARN) when it did, on the main task
 *                         only (elsewhere it returns). The engine throws away
 *                         a stopped tool's output and its work drawer.
 * The signal is only looked at, never cleared or caught: ImageOptim itself
 * links this file and waits for Ctrl-C in its own loop. (An exec exception
 * that latched it took Ctrl-C away from ImageOptim on the SMP Raspberry Pi,
 * 2026-12-10.) A task that waits in pthread_cond_wait() clears Ctrl-C (AROS
 * pthread treats it as a cancellation request), so a program whose main task
 * waits for worker threads can miss it; OxiPNG does. */
#include <stdlib.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <proto/exec.h>

ULONG __stack = 4 * 1024 * 1024;

static struct Task *aros_main_task;

void __attribute__((constructor)) aros_break_init(void)
{
    if (!aros_main_task)
        aros_main_task = FindTask(NULL);
}

int aros_break_pending(void)
{
    struct Task *t = aros_main_task;
    return t && (*(volatile ULONG *)&t->tc_SigRecvd & SIGBREAKF_CTRL_C) != 0;
}

void aros_exit_on_break(void)
{
    if (aros_break_pending() && FindTask(NULL) == aros_main_task)
        exit(RETURN_WARN);
}
