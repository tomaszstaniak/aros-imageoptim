/* SPDX-License-Identifier: GPL-2.0-or-later */
/* See io_engine.h. Tool choice, order, arguments and acceptance rules follow
 * ImageOptim's Job.m and Workers/ at 8a4651e; the comments name the source.
 *
 * Every tool works on copies in a drawer of its own in T: with names the engine
 * made (no spaces or quotes), so a user's file name never passes through a
 * tool's argument parser. The original is read once and replaced only by
 * io_save(), after the smaller result was written and checked next to it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <dos/exall.h>
#include "io_engine.h"
#include "io_proc.h"
#include "io_save.h"
#include "io_results.h"

void io_settings_default(io_settings *s)
{
    memset(s, 0, sizeof(*s));
    s->lossy = 0;
    s->jpeg_max_quality = 80;
    s->png_min_quality = 80;
    s->gif_quality = 80;
    s->level = 4;
    s->strip_png = 1;
    s->strip_jpeg = 1;
    s->preserve_dates = 0;
    s->zopfli = s->oxipng = s->advpng = 1;
    s->pngcrush = 0;               /* PngCrush2Enabled: NO */
    s->jpegoptim = s->jpegtran = 1;
    s->gifsicle = 1;
    s->svgcleaner = 1;
    s->guetzli = 0;                /* GuetzliEnabled: not set, NO */
    s->jobs = 4;
    s->low_priority = 0;
    s->col_original = 0;
    s->col_size = 1;
    s->col_savings = 1;
    s->col_tool = 0;
    strcpy(s->tooldir, "PROGDIR:Tools");
}

const char *io_type_name(enum io_type t)
{
    switch (t) {
    case IO_TYPE_PNG: return "PNG";
    case IO_TYPE_JPEG: return "JPEG";
    case IO_TYPE_GIF: return "GIF";
    case IO_TYPE_SVG: return "SVG";
    default: return "unknown";
    }
}

static const char *ext_of(enum io_type t)
{
    switch (t) {
    case IO_TYPE_PNG: return "png";
    case IO_TYPE_JPEG: return "jpg";
    case IO_TYPE_GIF: return "gif";
    default: return "svg";
    }
}

static void notify(io_job *j)
{
    if (j->q->changed)
        j->q->changed(j, j->q->changed_data);
}

static void set_state(io_job *j, enum io_state st, const char *msg)
{
    /* Job.m setStatus: a failure stays visible until ok/err replaces it. */
    j->state = st;
    snprintf(j->message, sizeof(j->message), "%s", msg);
    notify(j);
}

static LONG file_size(const char *name)
{
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    BPTR l;
    LONG n = -1;
    if (!fib)
        return -1;
    if ((l = Lock((STRPTR)name, SHARED_LOCK))) {
        if (Examine(l, fib) && fib->fib_DirEntryType < 0)
            n = fib->fib_Size;
        UnLock(l);
    }
    FreeDosObject(DOS_FIB, fib);
    return n;
}

/* Copy from to to; returns bytes copied or -1. */
LONG io_copy_file(const char *from, const char *to)
{
    static UBYTE buf[32768];
    BPTR in = Open((STRPTR)from, MODE_OLDFILE), out;
    LONG total = 0, n;
    if (!in)
        return -1;
    if (!(out = Open((STRPTR)to, MODE_NEWFILE))) {
        Close(in);
        return -1;
    }
    while ((n = Read(in, buf, sizeof(buf))) > 0) {
        if (Write(out, buf, n) != n) {
            n = -1;
            break;
        }
        total += n;
    }
    Close(in);
    if (!Close(out))
        n = -1;
    return n < 0 ? -1 : total;
}

/* File.m initWithData: PNG, JPEG, GIF by their first bytes, SVG also by name. */
static enum io_type detect(const char *path, LONG size)
{
    static const UBYTE png[] = {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a};
    static const UBYTE jpeg[] = {0xff, 0xd8, 0xff};
    static const UBYTE gif[] = {0x47, 0x49, 0x46, 0x38};
    UBYTE h[6];
    BPTR f;
    const char *dot;
    if (size < 6 || !(f = Open((STRPTR)path, MODE_OLDFILE)))
        return IO_TYPE_UNKNOWN;
    if (Read(f, h, 6) != 6) {
        Close(f);
        return IO_TYPE_UNKNOWN;
    }
    Close(f);
    if (!memcmp(h, png, sizeof(png))) return IO_TYPE_PNG;
    if (!memcmp(h, jpeg, sizeof(jpeg))) return IO_TYPE_JPEG;
    if (!memcmp(h, gif, sizeof(gif))) return IO_TYPE_GIF;
    if (!memcmp(h, "<svg", 4)) return IO_TYPE_SVG;
    dot = strrchr(path, '.');
    if (dot && !strcasecmp(dot, ".svg")) return IO_TYPE_SVG;
    return IO_TYPE_UNKNOWN;
}

static int is_large(const io_job *j)
{
    return j->type == IO_TYPE_PNG ? j->size_best > 250 * 1024 : j->size_best > 1024 * 1024;
}

static int is_small(const io_job *j)
{
    return j->type == IO_TYPE_PNG ? j->size_best < 2048 : j->size_best < 10 * 1024;
}

/* A tool stopped with Ctrl-C can leave files of its own in the work drawer
 * (advpng's temporary copy, for one). The drawer is this job's alone
 * (T:ImageOptim-<task>-<job>): its plain files go by their exact names, then
 * the drawer. Drawers in it are left alone; the engine never makes any. */
static void remove_leftovers(const char *work)
{
    char name[128];
    int round;
    for (round = 0; round < 8; round++) {
        struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
        BPTR l = Lock((STRPTR)work, SHARED_LOCK);
        int found = 0;
        if (l && fib && Examine(l, fib) && fib->fib_DirEntryType > 0) {
            while (ExNext(l, fib)) {
                if (fib->fib_DirEntryType >= 0)
                    continue;
                if (snprintf(name, sizeof(name), "%s/%s", work, fib->fib_FileName) < (int)sizeof(name)) {
                    found = 1;
                    break;          /* delete outside the scan, then look again */
                }
            }
        }
        if (l) UnLock(l);
        if (fib) FreeDosObject(DOS_FIB, fib);
        if (!found)
            break;
        if (!DeleteFile((STRPTR)name))
            break;
    }
    DeleteFile((STRPTR)work);
}

static void remove_work(io_job *j)
{
    /* Only the names the engine made: in.*, t<n>.*, o<n>.txt. */
    char name[128];
    int i;
    if (!j->work[0])
        return;
    snprintf(name, sizeof(name), "%s/in.%s", j->work, ext_of(j->type));
    DeleteFile((STRPTR)name);
    for (i = 0; i <= j->serial; i++) {
        snprintf(name, sizeof(name), "%s/t%d.%s", j->work, i, ext_of(j->type));
        DeleteFile((STRPTR)name);
        snprintf(name, sizeof(name), "%s/o%d.txt", j->work, i);
        DeleteFile((STRPTR)name);
    }
    if (!DeleteFile((STRPTR)j->work))
        remove_leftovers(j->work);
    j->work[0] = 0;
}

/* Job.m doEnqueueWorkersInCPUQueue: which tools, in which order. The order is
 * the one ImageOptim gets when its queue is busy: steps with side effects
 * (lossy conversion, metadata removal, zopfli's lossy_transparent) run first,
 * one after another, then the purely lossless ones. */
static void plan(io_job *j, int again)
{
    const io_settings *s = &j->set;
    int level = s->level, n = 0;
    j->nsteps = 0;
    switch (j->type) {
    case IO_TYPE_PNG: {
        int crush = s->pngcrush;
        if (again)
            level++;
        if (s->lossy && !j->lossy_converted && s->png_min_quality < 100 && s->png_min_quality > 30) {
            j->steps[n++] = IO_PNGQUANT;
            j->lossy_converted = 1;
        }
        if (level < 2 && s->oxipng)
            crush = 0;
        if (crush && s->strip_png) j->steps[n++] = IO_PNGCRUSH;
        if (s->zopfli) j->steps[n++] = IO_ZOPFLI;
        if (crush && !s->strip_png) j->steps[n++] = IO_PNGCRUSH;
        if (s->oxipng) j->steps[n++] = IO_OXIPNG;
        /* AdvPNG drops metadata: only when the user allowed that. */
        if (s->advpng && s->strip_png) j->steps[n++] = IO_ADVPNG;
        break;
    }
    case IO_TYPE_JPEG:
        /* Job.m: Guetzli on the first run when it is switched on and the JPEG
         * quality is 80 or more, with lossy minification on or off. */
        if (!j->lossy_converted && !again && s->guetzli && s->jpeg_max_quality >= 80) {
            j->steps[n++] = IO_GUETZLI;
            j->lossy_converted = 1;
        }
        if (s->jpegoptim) j->steps[n++] = IO_JPEGOPTIM;
        if (s->jpegtran) j->steps[n++] = IO_JPEGTRAN;
        break;
    case IO_TYPE_GIF:
        if (s->gifsicle) {
            if (s->lossy && !j->lossy_converted && s->gif_quality < 100 && s->gif_quality > 30) {
                j->steps[n++] = IO_GIFSICLE_LOSSY;
                j->lossy_converted = 1;
            } else {
                j->steps[n++] = IO_GIFSICLE;
                if (level > 1)
                    j->steps[n++] = IO_GIFSICLE_INTERLACED;
            }
        }
        break;
    case IO_TYPE_SVG:
        if (s->svgcleaner) j->steps[n++] = IO_SVGCLEANER;
        break;
    default:
        break;
    }
    j->nsteps = n;
    j->step = 0;
    j->run_level = level;
    {
        /* Job.m setSettingsHash: what the tools will do to this file. */
        int v[12];
        ULONG h = io_hash(IO_HASH_START, "aros1", 5);
        v[0] = j->type; v[1] = level; v[2] = s->lossy; v[3] = s->jpeg_max_quality;
        v[4] = s->png_min_quality; v[5] = s->gif_quality; v[6] = s->strip_png; v[7] = s->strip_jpeg;
        v[8] = n; v[9] = v[10] = v[11] = 0;
        h = io_hash(h, v, sizeof(v));
        h = io_hash(h, j->steps, (int)(n * sizeof(j->steps[0])));
        j->settings_hash = h;
    }
}

static const char *tool_prog(enum io_tool t)
{
    switch (t) {
    case IO_PNGQUANT: return "pngquant";
    case IO_PNGCRUSH: return "pngcrush";
    case IO_ZOPFLI: return "zopflipng";
    case IO_OXIPNG: return "oxipng";
    case IO_ADVPNG: return "advpng";
    case IO_GUETZLI: return "guetzli";
    case IO_JPEGOPTIM: return "jpegoptim";
    case IO_JPEGTRAN: return "jpegtran";
    case IO_SVGCLEANER: return "svgcleaner";
    default: return "gifsicle";
    }
}

/* Tool names as ImageOptim shows them in its Best Tool column. */
static const char *tool_label(const io_job *j, enum io_tool t, char *buf, int len)
{
    const io_settings *s = &j->set;
    switch (t) {
    case IO_PNGQUANT: return "pngquant";
    case IO_PNGCRUSH: return "Pngcrush";
    case IO_ZOPFLI: return "Zopfli";
    case IO_OXIPNG: return "OxiPNG";
    case IO_ADVPNG: return "AdvPNG";
    case IO_GUETZLI: return "Guetzli";
    case IO_JPEGOPTIM:
        if (s->lossy && s->jpeg_max_quality > 10 && s->jpeg_max_quality < 100) {
            snprintf(buf, len, "JpegOptim %d%%", s->jpeg_max_quality);
            return buf;
        }
        return "JpegOptim";
    case IO_JPEGTRAN: return "MozJPEG";
    case IO_GIFSICLE_LOSSY: return "Giflossy";
    case IO_GIFSICLE_INTERLACED: return "Gifsicle interlaced";
    case IO_GIFSICLE: return "Gifsicle";
    default: return "Svgcleaner";
    }
}

/* CommandWorker timelimitForLevel. */
static long timelimit(const io_job *j, int level)
{
    long t = 10 + j->size_best / 1024, m = 8 + level * 13;
    return t < m ? t : m;
}

static int jpeg_lossy(const io_settings *s)
{
    int mq = s->lossy ? s->jpeg_max_quality : 100;
    return mq > 10 && mq < 100;
}

/* The argument line of one step; also copies the input for in-place tools. */
static int make_args(io_job *j, enum io_tool t, char *a, int len)
{
    const io_settings *s = &j->set;
    int L = j->run_level;
    switch (t) {
    case IO_PNGQUANT: { /* PngquantWorker; output as a file instead of stdout */
        int speed = 7 - L < 3 ? 7 - L : 3, q = s->png_min_quality, qmax = q + 20 > 100 ? 100 : q + 20;
        if (speed < 1) speed = 1;
        snprintf(a, len, "256 --skip-if-larger -s%d --quality %d-%d --force --output %s -- %s",
                 speed, q, qmax, j->tmp, j->best);
        break;
    }
    case IO_PNGCRUSH: { /* PngCrushWorker */
        int brute = is_small(j) || (L >= 6 && !is_large(j));
        snprintf(a, len, "%s%s-nofilecheck -bail -blacken -reduce -cc -- %s %s",
                 brute ? "-brute " : "", s->strip_png ? "-rem alla " : "", j->best, j->tmp);
        break;
    }
    case IO_ZOPFLI: { /* ZopfliWorker */
        int it = 3 + 3 * L;
        const char *filters = "0pme";
        double tl = (double)timelimit(j, L);
        int alt = j->runs > 0;
        if (is_large(j)) {
            it = 5 + it / 3;
            filters = "p";
        }
        if (alt) {
            tl *= 1.4;
            filters = "bp";
        } else
            tl *= 0.8;
        snprintf(a, len, "--timelimit=%lu --iterations=%d --filters=%s %s--lossy_transparent -y %s %s",
                 (unsigned long)tl, it, filters,
                 s->strip_png ? "" : "--keepchunks=tEXt,zTXt,iTXt,gAMA,sRGB,iCCP,bKGD,pHYs,sBIT,tIME,oFFs,acTL,fcTL,fdAT,prVW,mkBF,mkTS,mkBS,mkBT ",
                 j->best, j->tmp);
        break;
    }
    case IO_OXIPNG: { /* OxiPngWorker */
        int o = L < 2 ? 2 : L > 6 ? 6 : L;
        snprintf(a, len, "%s-o%d -i0 -a --out %s -- %s", s->strip_png ? "--strip=safe " : "", o, j->tmp, j->best);
        break;
    }
    case IO_ADVPNG: { /* AdvCompWorker: in place on a copy */
        int l = L < 1 ? 1 : L > 4 ? 4 : L;
        if (io_copy_file(j->best, j->tmp) < 0)
            return -1;
        snprintf(a, len, "-%d -z -- %s", l, j->tmp);
        break;
    }
    case IO_GUETZLI: { /* GuetzliWorker (ImageOptim first converts to sRGB PNG with Cocoa) */
        int q = s->jpeg_max_quality;     /* planned when the quality is 80 or more */
        if (q < 84) q = 84;
        snprintf(a, len, "--quality %d --memlimit %d %s %s", q, is_small(j) ? 2000 : 6000, j->best, j->tmp);
        break;
    }
    case IO_JPEGOPTIM: { /* JpegoptimWorker: in place on a copy */
        int lossy = jpeg_lossy(s);
        char m[16] = "";
        if (io_copy_file(j->best, j->tmp) < 0)
            return -1;
        if (lossy)
            snprintf(m, sizeof(m), "-m%d ", s->jpeg_max_quality);
        snprintf(a, len, "%s%s %s -v -- %s", m, s->strip_jpeg ? "--strip-all" : "--strip-none",
                 lossy ? "--all-progressive" : "--all-normal", j->tmp);
        break;
    }
    case IO_JPEGTRAN: /* JpegtranWorker */
        snprintf(a, len, "-copy %s -optimize -outfile %s %s", s->strip_jpeg ? "none" : "all", j->tmp, j->best);
        break;
    case IO_GIFSICLE_LOSSY:
    case IO_GIFSICLE:
    case IO_GIFSICLE_INTERLACED: { /* GifsicleWorker */
        char lossy[24] = "";
        if (t == IO_GIFSICLE_LOSSY) {
            int loss = (int)(pow(100 - s->gif_quality, 1.8) / 5.0);
            if (is_small(j)) loss = 1 + loss / 8;
            else if (!is_large(j)) loss = 1 + loss / 2;
            snprintf(lossy, sizeof(lossy), "--lossy=%d ", loss);
        }
        snprintf(a, len, "%s-o %s %s -O3 --careful --no-comments --no-names --same-delay --same-loopcount --no-warnings -- %s",
                 lossy, j->tmp, t == IO_GIFSICLE_INTERLACED ? "--interlace" : "--no-interlace", j->best);
        break;
    }
    case IO_SVGCLEANER: /* SvgcleanerWorker; output as a file instead of stdout */
        snprintf(a, len, "%s %s", j->best, j->tmp);
        break;
    }
    return 0;
}

/* Job.m updateBestToolName, for the tools that improved the file in this job. */
static void record_tool(io_job *j, const char *name, LONG oldsz, LONG newsz)
{
    double ratio = (double)oldsz / (double)newsz;
    if (newsz <= j->size_best || !j->tool_smallest[0])
        snprintf(j->tool_smallest, sizeof(j->tool_smallest), "%s", name);
    if (ratio > j->best_ratio) {
        j->best_ratio = ratio;
        snprintf(j->tool_ratio, sizeof(j->tool_ratio), "%s", name);
    }
}

const char *io_job_besttool(const io_job *j, char *buf, int len)
{
    if (j->tool_ratio[0] && j->tool_smallest[0] && strcmp(j->tool_ratio, j->tool_smallest))
        snprintf(buf, len, "%s+%s", j->tool_ratio, j->tool_smallest);
    else
        snprintf(buf, len, "%s", j->tool_smallest[0] ? j->tool_smallest : j->tool_ratio);
    return buf;
}

static void finish_job(io_job *j)
{
    j->running = 0;
    j->save_pending = 0;
    j->q->active--;
    remove_work(j);
}

static void end_run(io_job *j)
{
    char err[120], tools[80];
    if (j->cancelled) {
        set_state(j, IO_FAILED, "Stopped");
    } else if (j->state == IO_FAILED) {
        /* message already set */
    } else if (j->size_best < j->size_input) {
        /* Job.m saveResultAndUpdateStatus */
        char v[8], msg[200];
        int r;
        if (!j->save_pending && GetVar("ImageOptimTestPauseBeforeSave", v, sizeof(v), 0) > 0)
            Delay(50 * atoi(v));          /* test aid: time to change the file */
        char bak[1100];
        const char *keep = NULL;
        /* Keep originals: the first original of this session becomes
         * name.bak.ext; Again keeps that one and drops the intermediate. */
        if (j->set.keep_originals && !j->backup_kept && io_backup_name(j->path, bak, sizeof(bak))) {
            BPTR l = Lock((STRPTR)bak, SHARED_LOCK);
            if (l) {
                /* An earlier original is kept already: it stays the one to
                 * go back to, never overwritten. */
                UnLock(l);
                j->backup_kept = 1;
                j->backup_size = -1;
                snprintf(j->note, sizeof(j->note), "%s is kept as the original", FilePart((STRPTR)bak));
            } else
                keep = bak;
        }
        r = io_save(j->path, j->best, j->crc_input, j->size_input, j->set.preserve_dates, keep, !j->q->nowait,
                    j->warning, sizeof(j->warning), err, sizeof(err));
        if (r >= 0 && keep) {
            j->backup_kept = 1;
            j->backup_size = j->size_input;
        }
        if (r == IO_SAVE_BUSY) {
            /* Another ImageOptim is saving: keep the result and the slot, try
             * again at the next step. */
            if (!j->save_pending) {
                j->save_pending = 1;
                snprintf(j->message, sizeof(j->message), "Waiting for another ImageOptim to finish saving");
                notify(j);
            }
            return;
        }
        if (r >= 0) {
            if (r > 0)
                snprintf(msg, sizeof(msg), "Optimized with %s, but %s", io_job_besttool(j, tools, sizeof(tools)), j->warning);
            else
                snprintf(msg, sizeof(msg), "Optimized successfully with %s", io_job_besttool(j, tools, sizeof(tools)));
            j->runs++;
            set_state(j, IO_OPTIMIZED, msg);
        } else {
            snprintf(msg, sizeof(msg), "Optimized file could not be saved: %s", err);
            set_state(j, IO_FAILED, msg);
        }
    } else {
        j->runs++;
        /* Job.m saveResultAndUpdateStatus: remembered when every tool ran */
        if (j->step >= j->nsteps)
            io_results_add(j->crc_input, j->size_input, j->settings_hash);
        set_state(j, IO_NOGAIN, "File cannot be optimized any further");
    }
    finish_job(j);
}

/* Job.m setFileOptimized:toolName: plus each worker's own acceptance rule. */
static void finish_step(io_job *j, LONG rc)
{
    const io_settings *s = &j->set;
    enum io_tool t = j->steps[j->step];
    LONG newsz = file_size(j->tmp), old = j->size_best;
    int ok;
    char lbl[32];

    if (t == IO_PNGQUANT)
        ok = rc == 0 || rc == 98 || rc == 99;   /* 98/99: skipped, nothing written */
    else
        ok = rc == 0;
    if (ok && newsz > 0) {
        int accept = newsz < old;
        if ((t == IO_PNGCRUSH || t == IO_ZOPFLI) && newsz <= 70)
            accept = 0;                 /* pngcrush may write only the PNG header */
        if (t == IO_JPEGOPTIM && jpeg_lossy(s) && !(old * 0.95 > newsz))
            accept = 0;                 /* lossy needs at least 5% */
        if (t == IO_GIFSICLE_LOSSY &&
            !((double)newsz * (105 + (100 - s->gif_quality) / 2) / 100 < old))
            accept = 0;
        if (accept) {
            record_tool(j, tool_label(j, t, lbl, sizeof(lbl)), old, newsz);
            snprintf(j->best, sizeof(j->best), "%s", j->tmp);
            j->size_best = newsz;
            notify(j);
        }
    }
    if (strcmp(j->best, j->tmp))
        DeleteFile((STRPTR)j->tmp);
    DeleteFile((STRPTR)j->out);
    j->step++;
}

static int start_step(io_job *j)
{
    io_queue *q = j->q;
    enum io_tool t = j->steps[j->step];
    char args[900], prog[320], err[160], msg[200];
    io_proc *p = j->proc;

    j->serial++;
    snprintf(j->tmp, sizeof(j->tmp), "%s/t%d.%s", j->work, j->serial, ext_of(j->type));
    snprintf(j->out, sizeof(j->out), "%s/o%d.txt", j->work, j->serial);
    snprintf(prog, sizeof(prog), "%s", j->set.tooldir);
    AddPart((STRPTR)prog, (STRPTR)tool_prog(t), sizeof(prog));
    if (make_args(j, t, args, sizeof(args)) < 0) {
        set_state(j, IO_FAILED, "Can't write a working copy in T:");
        return -1;
    }
    if (io_proc_start(p, prog, tool_prog(t), args, j->out, q->sig, j->set.low_priority, err, sizeof(err)) < 0) {
        snprintf(msg, sizeof(msg), "%s failed to start (%s)", tool_prog(t), err);
        set_state(j, IO_FAILED, msg);
        return -1;
    }
    if (q->log) {
        q->log(j, tool_prog(t), args, q->changed_data);
        if (j->set.low_priority) {
            /* the priority the process got, for DEBUG */
            struct Process *pr;
            Forbid();
            pr = p->exited ? NULL : p->proc;
            snprintf(msg, sizeof(msg), "runs at priority %d", pr ? pr->pr_Task.tc_Node.ln_Pri : 0);
            Permit();
            if (pr)
                q->log(j, tool_prog(t), msg, q->changed_data);
        }
    }
    snprintf(msg, sizeof(msg), "Started %s", tool_prog(t));
    snprintf(j->message, sizeof(j->message), "%s", msg);
    notify(j);
    return 0;
}

/* Advance a running job until a tool runs or the job ends. */
static void advance(io_job *j)
{
    while (j->step < j->nsteps) {
        if (start_step(j) == 0)
            return;
        end_run(j);
        return;
    }
    end_run(j);
}

static void begin_run(io_job *j)
{
    io_queue *q = j->q;
    char in[96], note[160];
    LONG size;
    int again, changed;

    j->cancelled = 0;
    j->running = 1;
    q->active++;
    j->state = IO_RUNNING;
    snprintf(j->message, sizeof(j->message), "Inspecting file");
    notify(j);

    j->note[0] = 0;
    j->warning[0] = 0;
    j->set = q->set;          /* fixed for this run; Again takes the current ones */
    j->save_pending = 0;
    {
        int r = io_recover(j->path, !q->nowait, note, sizeof(note));
        if (r == IO_SAVE_BUSY) {
            /* Another ImageOptim is saving: back to the queue, retried later. */
            j->running = 0;
            q->active--;
            j->state = IO_WAITING;
            j->busy_retry = 1;
            snprintf(j->message, sizeof(j->message), "Waiting for another ImageOptim to finish saving");
            notify(j);
            return;
        }
        j->busy_retry = 0;
        if (r < 0) {
            /* An unclear state beside the file: the user decides. */
            set_state(j, IO_FAILED, note);
            j->running = 0;
            q->active--;
            return;
        }
        if (r > 0) {
            snprintf(j->note, sizeof(j->note), "%s", note);
            snprintf(j->message, sizeof(j->message), "%s", note);
            notify(j);
        }
    }
    size = file_size(j->path);
    if (size <= 0) {
        set_state(j, IO_FAILED, "Can't open the file");
        j->running = 0;
        q->active--;
        return;
    }
    /* Job.m: a file changed since our last save starts again from scratch. */
    changed = j->runs > 0 && size != j->size_best;
    again = j->runs > 0 && !changed;
    if (!again) {
        j->size_original = size;
        j->lossy_converted = 0;
        j->tool_smallest[0] = j->tool_ratio[0] = 0;
        j->best_ratio = 0;
        if (changed) {
            j->runs = 0;
            j->backup_kept = 0;     /* a kept copy is of the earlier content */
        }
    }
    j->size_input = j->size_best = size;
    j->type = detect(j->path, size);
    if (j->type == IO_TYPE_UNKNOWN) {
        set_state(j, IO_FAILED, "File is neither PNG, GIF nor JPEG");
        j->running = 0;
        q->active--;
        return;
    }
    plan(j, again);
    if (!j->nsteps) {
        set_state(j, IO_FAILED, "All necessary tools have been disabled in Preferences");
        j->running = 0;
        q->active--;
        return;
    }
    j->serial = 0;
    snprintf(j->work, sizeof(j->work), "T:ImageOptim-%08lx-%p", (unsigned long)(IPTR)FindTask(NULL), (void *)j);
    {
        BPTR d = CreateDir((STRPTR)j->work);
        if (!d) {
            j->work[0] = 0;
            set_state(j, IO_FAILED, "Can't create a working drawer in T:");
            j->running = 0;
            q->active--;
            return;
        }
        UnLock(d);
    }
    snprintf(in, sizeof(in), "%s/in.%s", j->work, ext_of(j->type));
    if (io_copy_file(j->path, in) != size || io_crc_file(in, &j->crc_input, &size) < 0 || size != j->size_input) {
        set_state(j, IO_FAILED, "Can't open the file");
        remove_work(j);
        j->running = 0;
        q->active--;
        return;
    }
    snprintf(j->best, sizeof(j->best), "%s", in);
    /* Job.m: "Skipping, because it has been optimized before". Not on
     * Again: the user asked for the tools to run. */
    if (!again && io_results_known(j->crc_input, j->size_input, j->settings_hash)) {
        remove_work(j);
        j->runs++;
        set_state(j, IO_NOGAIN, "File cannot be optimized any further");
        j->running = 0;
        q->active--;
        return;
    }
    advance(j);
}

int io_queue_init(io_queue *q, const io_settings *s)
{
    memset(q, 0, sizeof(*q));
    q->set = *s;
    if (q->set.jobs < 1) q->set.jobs = 1;
    q->sig = AllocSignal(-1);
    return q->sig < 0 ? -1 : 0;
}

void io_queue_free(io_queue *q)
{
    io_job *j = q->head, *n;
    while (j) {
        n = j->next;
        free(j->proc);
        free(j->path);
        free(j);
        j = n;
    }
    if (q->sig >= 0)
        FreeSignal(q->sig);
    q->head = NULL;
    io_results_free();
}

static int same_file(const char *a, const char *b)
{
    BPTR la, lb;
    int same = 0;
    if (!strcmp(a, b))
        return 1;
    if ((la = Lock((STRPTR)a, SHARED_LOCK))) {
        if ((lb = Lock((STRPTR)b, SHARED_LOCK))) {
            same = SameLock(la, lb) == LOCK_SAME;
            UnLock(lb);
        }
        UnLock(la);
    }
    return same;
}

io_job *io_queue_add(io_queue *q, const char *path)
{
    io_job *j, **tail;
    for (j = q->head; j; j = j->next)
        if (same_file(j->path, path)) {
            if (!j->running && j->state != IO_WAITING)
                io_queue_again(j);
            return j;
        }
    j = calloc(1, sizeof(*j));
    if (!j || !(j->path = strdup(path)) || !(j->proc = calloc(1, sizeof(io_proc)))) {
        if (j) { free(j->path); free(j); }
        return NULL;
    }
    j->q = q;
    j->state = IO_WAITING;
    snprintf(j->message, sizeof(j->message), "Waiting to be optimized");
    for (tail = &q->head; *tail; tail = &(*tail)->next)
        ;
    *tail = j;
    notify(j);
    return j;
}

int io_wanted_name(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    return !strcasecmp(dot, ".png") || !strcasecmp(dot, ".jpg") || !strcasecmp(dot, ".jpeg") ||
           !strcasecmp(dot, ".gif") || !strcasecmp(dot, ".svg");
}

static int add_drawer(io_queue *q, const char *dir, int depth, void (*added)(io_job *, void *), void *data)
{
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    BPTR l;
    char path[1024];
    int n = 0;
    io_job *j;
    if (!fib)
        return 0;
    if ((l = Lock((STRPTR)dir, SHARED_LOCK)) && Examine(l, fib)) {
        while (ExNext(l, fib)) {
            snprintf(path, sizeof(path), "%s", dir);
            if (!AddPart((STRPTR)path, (STRPTR)fib->fib_FileName, sizeof(path)))
                continue;
            if (fib->fib_DirEntryType > 0) {
                if (depth < 32)
                    n += add_drawer(q, path, depth + 1, added, data);
            } else if (io_wanted_name(fib->fib_FileName) && !io_is_backup_name(fib->fib_FileName) &&
                       (j = io_queue_add(q, path))) {
                n++;
                if (added) added(j, data);
            }
        }
    }
    if (l) UnLock(l);
    FreeDosObject(DOS_FIB, fib);
    return n;
}

int io_queue_add_tree(io_queue *q, const char *path, void (*added)(io_job *, void *), void *data)
{
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
    BPTR l;
    int dir = 0, ok = 0;
    io_job *j;
    if (!fib)
        return 0;
    if ((l = Lock((STRPTR)path, SHARED_LOCK))) {
        if (Examine(l, fib)) {
            ok = 1;
            dir = fib->fib_DirEntryType > 0;
        }
        UnLock(l);
    }
    FreeDosObject(DOS_FIB, fib);
    if (ok && dir)
        return add_drawer(q, path, 0, added, data);
    if (!(j = io_queue_add(q, path)))
        return 0;
    if (added) added(j, data);
    return 1;
}

int io_queue_remove(io_queue *q, io_job *j)
{
    io_job **p;
    if (j->running)
        return -1;
    for (p = &q->head; *p; p = &(*p)->next)
        if (*p == j) {
            *p = j->next;
            free(j->proc);
            free(j->path);
            free(j);
            return 0;
        }
    return -1;
}

int io_job_can_revert(const io_job *j)
{
    char bak[1100];
    BPTR l;
    if (j->running || j->state == IO_WAITING || !io_backup_name(j->path, bak, sizeof(bak)))
        return 0;
    if (j->backup_kept)
        return 1;
    /* kept by an earlier run (another session or the command line) */
    if ((l = Lock((STRPTR)bak, SHARED_LOCK)))
        UnLock(l);
    return l != 0;
}

int io_job_revert(io_job *j)
{
    char bak[1100], err[160];
    int r;
    if (!io_job_can_revert(j) || !io_backup_name(j->path, bak, sizeof(bak)))
        return 0;
    r = io_revert(j->path, bak, j->backup_kept ? j->backup_size : -1, !j->q->nowait, err, sizeof(err));
    if (r == IO_SAVE_BUSY)
        return r;
    if (r < 0) {
        snprintf(j->message, sizeof(j->message), "Can't revert: %s", err);
        notify(j);
        return -1;
    }
    /* Job.m revert: the file is its original again. */
    j->backup_kept = 0;
    j->size_input = j->size_best = j->size_original = file_size(j->path);
    j->runs = 0;
    j->lossy_converted = 0;
    j->tool_smallest[0] = j->tool_ratio[0] = 0;
    j->best_ratio = 0;
    j->warning[0] = 0;
    set_state(j, IO_NOGAIN, "Reverted to original");
    return 1;
}

void io_queue_again(io_job *j)
{
    if (j->running)
        return;
    j->state = IO_WAITING;
    snprintf(j->message, sizeof(j->message), "Waiting to be optimized");
    notify(j);
}

ULONG io_queue_signals(const io_queue *q)
{
    return 1UL << q->sig;
}

int io_queue_busy(const io_queue *q)
{
    io_job *j;
    for (j = q->head; j; j = j->next)
        if (j->running || j->state == IO_WAITING)
            return 1;
    return 0;
}

void io_queue_cancel(io_queue *q)
{
    io_job *j;
    for (j = q->head; j; j = j->next) {
        if (j->running) {
            j->cancelled = 1;
            io_proc_poke(j->proc);
        } else if (j->state == IO_WAITING) {
            set_state(j, IO_FAILED, "Stopped");
        }
    }
}

void io_queue_step(io_queue *q)
{
    io_job *j;
    SetSignal(0, 1UL << q->sig);
    /* Finished tools first. */
    for (j = q->head; j; j = j->next) {
        io_proc *p = j->proc;
        if (j->running && !j->save_pending && p->proc && p->exited) {
            LONG rc = p->rc;
            io_proc_reap(p);
            if (j->cancelled) {
                end_run(j);
                continue;
            }
            finish_step(j, rc);
            advance(j);
        }
    }
    /* Saves that waited for the lock. */
    for (j = q->head; j; j = j->next)
        if (j->running && j->save_pending)
            end_run(j);
    /* Then new jobs, up to the limit. */
    for (j = q->head; j && q->active < q->set.jobs; j = j->next)
        if (j->state == IO_WAITING) {
            begin_run(j);
            if (j->busy_retry)
                break;        /* the lock is taken: the others would wait too */
        }
}

int io_queue_retry(const io_queue *q)
{
    io_job *j;
    for (j = q->head; j; j = j->next)
        if ((j->running && j->save_pending) || (j->state == IO_WAITING && j->busy_retry))
            return 1;
    return 0;
}
