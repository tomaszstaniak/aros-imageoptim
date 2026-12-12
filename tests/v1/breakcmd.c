/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test aid: breakcmd NAME
 * Sends Ctrl-C to the Shell process running the command NAME (the file part
 * of the command name, as Status shows it), then waits until no process runs
 * it any more and prints how long that took, in seconds with two decimals
 * (DateStamp ticks, 1/50 s). RC 5 when no process runs NAME, 10 after 600 s. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <dos/dosextens.h>

static struct Process *find(const char *name)
{
    ULONG n, max = MaxCli();
    for (n = 1; n <= max; n++) {
        struct Process *p = FindCliProc(n);
        struct CommandLineInterface *cli;
        char cmd[256];
        UBYTE *b;
        if (!p || !(cli = BADDR(p->pr_CLI)) || !cli->cli_Module)
            continue;
        b = BADDR(cli->cli_CommandName);
        if (!b)
            continue;
        snprintf(cmd, sizeof(cmd), "%.*s", (int)AROS_BSTR_strlen(cli->cli_CommandName),
                 AROS_BSTR_ADDR(cli->cli_CommandName));
        if (!strcasecmp(FilePart((STRPTR)cmd), name))
            return p;
    }
    return NULL;
}

static LONG ticks(void)
{
    struct DateStamp d;
    DateStamp(&d);
    return (d.ds_Days * 1440 + d.ds_Minute) * 3000 + d.ds_Tick;
}

int main(int argc, char **argv)
{
    struct Process *p;
    LONG t0;
    if (argc != 2) {
        printf("usage: breakcmd NAME\n");
        return RETURN_ERROR;
    }
    Forbid();
    p = find(argv[1]);
    if (p)
        Signal(&p->pr_Task, SIGBREAKF_CTRL_C);
    Permit();
    if (!p) {
        printf("breakcmd: no process runs %s\n", argv[1]);
        return RETURN_WARN;
    }
    t0 = ticks();
    for (;;) {
        LONG t;
        Forbid();
        p = find(argv[1]);
        Permit();
        t = ticks() - t0;
        if (!p) {
            printf("ended %ld.%02ld s after Ctrl-C\n", (long)(t / 50), (long)(t % 50) * 2);
            return RETURN_OK;
        }
        if (t > 600 * 50) {
            printf("still running 600 s after Ctrl-C\n");
            return RETURN_ERROR;
        }
        Delay(5);
    }
}
