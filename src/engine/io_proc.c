/* SPDX-License-Identifier: GPL-2.0-or-later */
/* See io_proc.h. The argument line goes to the program's C start-up code,
 * which splits it at spaces and honours double quotes; the engine only passes
 * names it made itself (no spaces, no quotes), never the user's file name. */
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include "io_proc.h"

static void proc_exit(IPTR rc, IPTR data)
{
    io_proc *p = (io_proc *)data;
    p->rc = (LONG)rc;
    p->exited = 1;
    Signal(p->parent, p->sigmask);
}

int io_proc_start(io_proc *p, const char *path, const char *name, const char *args,
                  const char *outfile, BYTE sigbit, int low, char *err, int errlen)
{
    LONG pri;
    BPTR seg, in, out;
    char line[1024];

    memset(p, 0, sizeof(*p));
    p->parent = FindTask(NULL);
    pri = p->parent->tc_Node.ln_Pri - (low ? 1 : 0);
    if (pri < -128) pri = -128;
    p->sigmask = 1UL << sigbit;
    if (snprintf(line, sizeof(line), "%s\n", args) >= (int)sizeof(line)) {
        snprintf(err, errlen, "%s: argument line too long", name);
        return -1;
    }
    if (!(seg = LoadSeg((STRPTR)path))) {
        snprintf(err, errlen, "cannot load %s", path);
        return -1;
    }
    in = Open("NIL:", MODE_OLDFILE);
    out = Open((STRPTR)outfile, MODE_NEWFILE);
    if (!in || !out) {
        snprintf(err, errlen, "cannot open the output of %s", name);
        if (in) Close(in);
        if (out) Close(out);
        UnLoadSeg(seg);
        return -1;
    }
    p->proc = CreateNewProcTags(NP_Seglist, (IPTR)seg, NP_FreeSeglist, TRUE,
                                NP_Name, (IPTR)name, NP_CommandName, (IPTR)name,
                                NP_Cli, TRUE, NP_Arguments, (IPTR)line,
                                NP_Input, (IPTR)in, NP_Output, (IPTR)out, NP_Error, (IPTR)out,
                                NP_CloseInput, TRUE, NP_CloseOutput, TRUE, NP_CloseError, FALSE,
                                NP_StackSize, 65536, NP_Priority, pri,
                                NP_HomeDir, (IPTR)BNULL,
                                NP_ExitCode, (IPTR)proc_exit, NP_ExitData, (IPTR)p,
                                TAG_END);
    if (!p->proc) {
        snprintf(err, errlen, "cannot start %s", name);
        Close(in);
        Close(out);
        UnLoadSeg(seg);
        return -1;
    }
    return 0;
}

void io_proc_poke(io_proc *p)
{
    Forbid();
    if (p->proc && !p->exited)
        Signal(&p->proc->pr_Task, SIGBREAKF_CTRL_C);
    Permit();
}

void io_proc_reap(io_proc *p)
{
    Delay(1);
    p->proc = NULL;
}
