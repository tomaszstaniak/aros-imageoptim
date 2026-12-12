/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ImageOptim engine: one job per file, a chain of compressors per job, several
 * jobs at once. Port of ImageOptim's Backend (Job.m and the Workers) to C for
 * AROS; the CLI, the Zune window and the ARexx port all drive this queue. */
#ifndef IO_ENGINE_H
#define IO_ENGINE_H

#include <exec/types.h>
#include <dos/dos.h>

/* Settings, with ImageOptim's defaults.plist names in the comments. */
typedef struct io_settings {
    int lossy;               /* LossyEnabled (NO) */
    int jpeg_max_quality;    /* JpegOptimMaxQuality (80) */
    int png_min_quality;     /* PngMinQuality (80) */
    int gif_quality;         /* GifQuality (80) */
    int level;               /* AdvPngLevel (4), used by every tool */
    int strip_png;           /* PngOutRemoveChunks (YES): remove PNG metadata */
    int strip_jpeg;          /* JpegTranStripAll (YES) */
    int strip_by_guetzli;    /* JpegTranStripAllSetByGuetzli (NO): Guetzli turned strip_jpeg on */
    int preserve_dates;      /* PreserveDates (NO) */
    int keep_originals;      /* AROS: keep the original as name.bak.ext (NO); ImageOptim
                                moves it to the Trash, which AROS does not have */
    int zopfli, oxipng, advpng, pngcrush, jpegoptim, jpegtran, gifsicle, svgcleaner, guetzli;
    int jobs;                /* RunConcurrentFiles (4) */
    int low_priority;        /* RunLowPriority (NO): compressors one priority below the program */
    /* The window's optional columns (AROS; ImageOptim keeps them with its
     * table): Original Size, Optimized Size, Savings, Best tool. */
    int col_original, col_size, col_savings, col_tool;
    char tooldir[256];       /* drawer of the compressors */
} io_settings;

void io_settings_default(io_settings *s);

enum io_type { IO_TYPE_UNKNOWN, IO_TYPE_PNG, IO_TYPE_JPEG, IO_TYPE_GIF, IO_TYPE_SVG };

enum io_state {
    IO_WAITING,      /* queued */
    IO_RUNNING,
    IO_OPTIMIZED,    /* a smaller file was saved */
    IO_NOGAIN,       /* "File cannot be optimized any further" */
    IO_FAILED
};

enum io_tool {
    IO_PNGQUANT, IO_PNGCRUSH, IO_ZOPFLI, IO_OXIPNG, IO_ADVPNG,
    IO_GUETZLI, IO_JPEGOPTIM, IO_JPEGTRAN,
    IO_GIFSICLE_LOSSY, IO_GIFSICLE, IO_GIFSICLE_INTERLACED,
    IO_SVGCLEANER
};

#define IO_MAXSTEPS 8

typedef struct io_job {
    struct io_job *next;
    struct io_queue *q;
    io_settings set;         /* the queue's settings, copied when a run starts:
                                tools, arguments, acceptance and save use these */
    int save_pending;        /* result ready, save waiting for the save lock */
    int busy_retry;          /* start waited for the save lock (recovery) */
    char *path;              /* the file's name exactly as DOS gave it */
    enum io_type type;
    enum io_state state;
    char message[200];       /* status text, as ImageOptim's tooltip */
    char note[160];          /* what io_recover() did before this run, or empty */
    char warning[160];       /* saved, but metadata or the old copy could not be handled */
    ULONG crc_input;         /* content this run started from */
    ULONG settings_hash;     /* steps and parameters of this run (io_results.h) */
    LONG size_original;      /* size before the first run (byteSizeOriginal) */
    LONG size_input;         /* size at the start of this run */
    LONG size_best;          /* current best (wipInput) */
    int runs;                /* completed runs: Again when > 0 */
    int lossy_converted;     /* lossy step done in this session */
    int backup_kept;         /* name.bak.ext made by this job (Keep originals) */
    LONG backup_size;        /* its size, checked before a revert */
    char tool_smallest[32], tool_ratio[32];
    double best_ratio;
    /* this run */
    char work[64];           /* T: drawer of this run */
    char best[96];           /* current best file in work */
    int nsteps, step, serial, run_level;
    enum io_tool steps[IO_MAXSTEPS];
    int running;
    char out[96];            /* output file of the running tool */
    char tmp[96];
    void *proc;              /* io_proc of the running tool */
    int cancelled;
    void *ui;                /* free for a frontend (the window: row shown) */
} io_job;

typedef struct io_queue {
    io_settings set;
    io_job *head;
    BYTE sig;                /* children's exit signal */
    int active;
    void (*changed)(io_job *, void *);   /* status changes, for the frontends */
    void *changed_data;
    void (*log)(io_job *, const char *tool, const char *args, void *);  /* optional */
    int nowait;              /* 1: never wait for the save lock (the window);
                                busy jobs are retried by io_queue_step */
} io_queue;

int io_queue_init(io_queue *q, const io_settings *s);   /* 0, or -1: no signal */
void io_queue_free(io_queue *q);                         /* jobs must be idle */
/* Add a file (DOS name bytes as given). A file already in the queue (also
 * under another spelling of its path) is not added twice: its job is returned,
 * queued again when it had finished. NULL: no memory. */
io_job *io_queue_add(io_queue *q, const char *path);
/* A file, or every PNG, JPEG, GIF and SVG file in a drawer and its drawers
 * (ImageOptim's DirScanner). Returns the number of files found (a file
 * already queued counts too); each job is passed to added (may be NULL). */
int io_queue_add_tree(io_queue *q, const char *path, void (*added)(io_job *, void *), void *data);
/* Take a job out of the queue and free it; refused (-1) while it runs. */
int io_queue_remove(io_queue *q, io_job *j);
/* 1 if the name has an extension the drawer search takes. */
int io_wanted_name(const char *name);
/* Queue a finished job again ("Again"): higher level, other zopfli strategy, no
 * second lossy step. */
void io_queue_again(io_job *j);
/* Start what can start and handle finished tools; call after Wait() returned
 * any bit of io_queue_signals(), and once after adding jobs. */
void io_queue_step(io_queue *q);
ULONG io_queue_signals(const io_queue *q);
int io_queue_busy(const io_queue *q);
/* 1 when a job waits for the save lock held by another ImageOptim (nowait
 * queues): call io_queue_step again after a short time. */
int io_queue_retry(const io_queue *q);
/* Ctrl-C to every running tool; their jobs end as IO_FAILED, files untouched. */
void io_queue_cancel(io_queue *q);

/* ImageOptim's Revert: the original kept as name.bak.ext (Keep originals)
 * back in place of the file. 1: done; 0: nothing kept for this file; -1:
 * failed (j->message says why); IO_SAVE_BUSY (-2): another ImageOptim is
 * saving, try again. Not while the job runs. */
int io_job_revert(io_job *j);
int io_job_can_revert(const io_job *j);

const char *io_type_name(enum io_type t);
const char *io_job_besttool(const io_job *j, char *buf, int len);

#endif
