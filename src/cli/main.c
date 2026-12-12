/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ImageOptim command line tool: the same engine and queue as the window.
 *
 *   ImageOptim FILES/M,GUI/S,LOSSY/S,LOSSLESS/S,QUALITY/N,LEVEL/N,
 *              KEEPMETADATA/S,STRIPMETADATA/S,PRESERVEDATES/S,KEEPORIGINALS/S,
 *              REPLACEORIGINALS/S,AGAIN/S,JOBS/N,TOOLS/K,QUIET/S,DEBUG/S
 *
 * Settings: the built-in values, then the saved ones (ENV:ImageOptim.prefs,
 * written by the window's Settings), then the arguments, for this call only.
 * LOSSY and LOSSLESS, KEEPMETADATA and STRIPMETADATA, KEEPORIGINALS and
 * REPLACEORIGINALS override the saved choice either way; naming both of a pair
 * is an error. LOSSLESS also leaves Guetzli out, which otherwise runs when
 * it is switched on (as in ImageOptim). KEEPORIGINALS keeps each original as
 * name.bak.ext.
 *
 * Without FILES, with GUI or from Workbench the window opens (src/gui), and
 * the files given are queued there.
 * FILES: files, drawers (searched for PNG, JPEG, GIF and SVG files, like
 * ImageOptim's DirScanner) or patterns. Names are used exactly as given.
 * AGAIN: after the first run, run every file once more (ImageOptim's Again).
 * DEBUG: print each tool's argument line as it starts (with GUI: to the
 *        window's output, e.g. Run >file).
 * Return code: 0 when every file was optimized or could not be made smaller,
 * 10 when any file failed, 5 when stopped with Ctrl-C or when a saved file
 * could not keep its metadata. A file named twice is optimized once. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <dos/dosasl.h>
#include <dos/rdargs.h>
#include "../engine/io_engine.h"
#include "../engine/io_prefs.h"

#include <workbench/startup.h>
#include "../version.h"
#include "../gui/gui.h"
static const char ver[] __attribute__((used)) = "$VER: ImageOptim " IO_VERSION " (" IO_DATE ")";

#define TEMPLATE "FILES/M,GUI/S,LOSSY/S,LOSSLESS/S,QUALITY/N,LEVEL/N,KEEPMETADATA/S,STRIPMETADATA/S,PRESERVEDATES/S,KEEPORIGINALS/S,REPLACEORIGINALS/S,AGAIN/S,JOBS/N,TOOLS/K,QUIET/S,DEBUG/S"
enum { A_FILES, A_GUI, A_LOSSY, A_LOSSLESS, A_QUALITY, A_LEVEL, A_KEEP, A_STRIP, A_DATES, A_KEEPORIG, A_REPLORIG, A_AGAIN, A_JOBS, A_TOOLS, A_QUIET, A_DEBUG, A_N };

static int quiet, failed;   /* failed: names that matched nothing */
static int warned;

static void changed(io_job *j, void *data)
{
    char tools[80];
    (void)data;
    if (j->state >= IO_OPTIMIZED && j->note[0])
        printf("%s: %s\n", j->path, j->note);
    switch (j->state) {
    case IO_OPTIMIZED:
        if (j->warning[0]) {
            warned++;
            printf("%s: warning: %s\n", j->path, j->warning);
        }
        if (!quiet)
            printf("%s: %ld -> %ld bytes, %.1f%% smaller, %s\n", j->path, (long)j->size_input,
                   (long)j->size_best, 100.0 - 100.0 * j->size_best / j->size_input,
                   io_job_besttool(j, tools, sizeof(tools)));
        break;
    case IO_NOGAIN:
        if (!quiet)
            printf("%s: %ld bytes, %s\n", j->path, (long)j->size_input, j->message);
        break;
    case IO_FAILED:
        printf("%s: error: %s\n", j->path, j->message);
        break;
    default:
        break;
    }
    fflush(stdout);
}

static void log_tool(io_job *j, const char *tool, const char *args, void *data)
{
    (void)data;
    printf("  %s [%s run %d]: %s %s\n", j->path, io_type_name(j->type), j->runs + 1, tool, args);
    fflush(stdout);
}

/* A name or a pattern; drawers are searched. */
static int add_arg(io_queue *q, const char *arg)
{
    struct AnchorPath *ap = calloc(1, sizeof(*ap) + 1024);
    LONG e;
    int n = 0;
    if (!ap)
        return 0;
    ap->ap_Strlen = 1024;
    for (e = MatchFirst((STRPTR)arg, ap); e == 0; e = MatchNext(ap)) {
        n += io_queue_add_tree(q, (char *)ap->ap_Buf, NULL, NULL);
    }
    MatchEnd(ap);
    free(ap);
    if (e == ERROR_OBJECT_NOT_FOUND && n == 0) {
        /* The original may be under "<name>.io-old" after an interrupted
         * save: the engine puts it back. */
        char old[1100];
        BPTR l;
        snprintf(old, sizeof(old), "%s.io-old", arg);
        if ((l = Lock((STRPTR)old, SHARED_LOCK))) {
            UnLock(l);
            if (io_queue_add(q, arg))
                return 1;
        }
    }
    if (e != ERROR_NO_MORE_ENTRIES && n == 0) {
        printf("%s: error: ", arg);
        fflush(stdout);
        PrintFault(e, NULL);
        failed++;
    }
    return n;
}

static int run(io_queue *q)
{
    int stopped = 0;
    io_queue_step(q);
    while (io_queue_busy(q)) {
        ULONG got = Wait(io_queue_signals(q) | SIGBREAKF_CTRL_C);
        if ((got & SIGBREAKF_CTRL_C) && !stopped) {
            stopped = 1;
            io_queue_cancel(q);
        }
        io_queue_step(q);
    }
    return stopped;
}

int main(int argc, char **argv)
{
    IPTR a[A_N] = {0};
    struct RDArgs *rd;
    io_settings s;
    io_queue q;
    STRPTR *files;
    int stopped, n = 0;

    if (argc == 0) {
        io_settings_default(&s);
        io_prefs_load(&s);
        return io_gui_run(&s, NULL, 0, (struct WBStartup *)argv, NULL);
    }
    rd = ReadArgs((STRPTR)TEMPLATE, a, NULL);
    if (!rd) {
        PrintFault(IoErr(), (STRPTR)"ImageOptim");
        return RETURN_FAIL;
    }
    if ((a[A_LOSSY] && a[A_LOSSLESS]) || (a[A_KEEP] && a[A_STRIP]) || (a[A_KEEPORIG] && a[A_REPLORIG])) {
        printf("ImageOptim: LOSSY and LOSSLESS, KEEPMETADATA and STRIPMETADATA, KEEPORIGINALS and "
               "REPLACEORIGINALS exclude each other\n");
        FreeArgs(rd);
        return RETURN_ERROR;
    }
    io_settings_default(&s);
    io_prefs_load(&s);
    if (a[A_LOSSY]) s.lossy = 1;
    if (a[A_LOSSLESS]) s.lossy = s.guetzli = 0;   /* Guetzli re-encodes the picture */
    if (a[A_QUALITY]) {
        int v = (int)*(LONG *)a[A_QUALITY];
        s.jpeg_max_quality = s.png_min_quality = s.gif_quality = v;
    }
    if (a[A_LEVEL]) s.level = (int)*(LONG *)a[A_LEVEL];
    if (a[A_KEEP]) s.strip_png = s.strip_jpeg = 0;
    if (a[A_STRIP]) s.strip_png = s.strip_jpeg = 1;
    if (a[A_DATES]) s.preserve_dates = 1;
    if (a[A_KEEPORIG]) s.keep_originals = 1;
    if (a[A_REPLORIG]) s.keep_originals = 0;
    if (a[A_JOBS]) s.jobs = (int)*(LONG *)a[A_JOBS];
    if (a[A_TOOLS]) snprintf(s.tooldir, sizeof(s.tooldir), "%s", (char *)a[A_TOOLS]);
    quiet = a[A_QUIET] != 0;
    if (a[A_GUI] || !a[A_FILES] || !*(STRPTR *)a[A_FILES]) {
        int k = 0, r;
        STRPTR *f = (STRPTR *)a[A_FILES];
        while (f && f[k]) k++;
        r = io_gui_run(&s, (char **)f, k, NULL, a[A_DEBUG] ? log_tool : NULL);
        FreeArgs(rd);
        return r;
    }

    if (io_queue_init(&q, &s) < 0) {
        printf("ImageOptim: no free signal\n");
        FreeArgs(rd);
        return RETURN_FAIL;
    }
    q.changed = changed;
    if (a[A_DEBUG])
        q.log = log_tool;
    for (files = (STRPTR *)a[A_FILES]; *files; files++)
        n += add_arg(&q, (char *)*files);
    stopped = run(&q);
    if (a[A_AGAIN] && !stopped) {
        io_job *j;
        for (j = q.head; j; j = j->next)
            if (j->state == IO_OPTIMIZED || j->state == IO_NOGAIN)
                io_queue_again(j);
        stopped = run(&q);
    }
    {
        /* Per file, over all runs: smaller than it was before the first run. */
        int opt = 0, same = 0, bad = 0;
        long long saved = 0;
        io_job *j;
        n = 0;
        for (j = q.head; j; j = j->next) {
            n++;
            if (j->cancelled || (j->state == IO_FAILED && !strcmp(j->message, "Stopped")))
                continue;          /* stopped: counted by the return code, not as failed */
            if (j->state == IO_FAILED || j->state == IO_WAITING || j->size_original <= 0)
                bad++;
            else if (j->size_best < j->size_original) {
                opt++;
                saved += j->size_original - j->size_best;
            } else
                same++;
        }
        failed = bad + failed;
        if (!quiet)
            printf("%d file%s: %d optimized, %d no gain, %d failed; %lld bytes saved\n", n, n == 1 ? "" : "s",
                   opt, same, failed, saved);
    }
    io_queue_free(&q);
    FreeArgs(rd);
    /* A real failure is reported even when the run was stopped later. */
    return failed ? RETURN_ERROR : (stopped || warned) ? RETURN_WARN : RETURN_OK;
}
