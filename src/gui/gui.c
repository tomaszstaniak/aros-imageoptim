/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ImageOptim's window, after the behaviour of its macOS main window
 * (Base.lproj/ImageOptim.xib, ImageOptimController.m, FilesController.m):
 * drop files or drawers, each file is one row with its state, size and
 * saving; Again runs the finished files once more; the line below sums up.
 * Built on Zune with zunekit's zk_table and zk_drop. The look is AROS's.
 *
 * File names are the DOS bytes the engine keeps. The table shows them
 * converted from the system's character set (ENV:CHARSET) to UTF-8 and drawn
 * through zunekit's zk_list, so a national letter is drawn as itself whatever
 * the screen font's own set; control characters are replaced in the display
 * only, so that a name cannot carry NList format codes. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <proto/asl.h>
#include <proto/workbench.h>
#include <libraries/mui.h>
#include <MUI/NList_mcc.h>
#include <libraries/asl.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#include <rexx/storage.h>
#include <rexx/errors.h>
#include <proto/rexxsyslib.h>
#include <devices/timer.h>
#include <aros/asmcall.h>
#include <aros/macros.h>
#include "zk_table.h"
#include "zk_drop.h"
#include "zk_text_aros.h"
#include "gui.h"
#include "../engine/io_prefs.h"
#include "../engine/io_save.h"
#include "../version.h"
#include "strings.h"
#include "clip.h"
#include <proto/locale.h>
#include <libraries/locale.h>
#include <proto/utility.h>
#include <utility/date.h>
#include <dos/dostags.h>

enum {
    ID_DROP = 1, ID_ADD, ID_AGAIN, ID_STOP, ID_DELETE, ID_DELETE_DONE, ID_ABOUT, ID_LOSSY,
    ID_ACTIVE, ID_SHOW, ID_REVERT, ID_PREFS, ID_PSAVE, ID_PUSE, ID_PCANCEL,
    ID_COPY, ID_DATAURL, ID_PASTE, ID_SELECTALL, ID_QUICKLOOK,
    ID_COL_ORIGINAL, ID_COL_SIZE, ID_COL_SAVINGS, ID_COL_TOOL, ID_PGUETZLI, ID_PJSTRIP
};

struct Library *WorkbenchBase;
struct RxsLib *RexxSysBase;
struct LocaleBase *LocaleBase;

/* --- texts (locale.library catalog ImageOptim.catalog, src/gui/strings.h) */

static struct Catalog *catalog;
static const char *const english[MSG_COUNT] = {
#define S(id, en, up) en,
    IO_STRINGS
#undef S
};

const char *tr(enum io_msg id)
{
    if (id >= MSG_COUNT)
        return "";
    return catalog ? (const char *)GetCatalogStr(catalog, id, (STRPTR)english[id]) : english[id];
}

static void locale_close(void)
{
    if (LocaleBase) {
        CloseCatalog(catalog);
        CloseLibrary((struct Library *)LocaleBase);
    }
    catalog = NULL;
    LocaleBase = NULL;
}

/* The same in UTF-8, for the table (zk_list draws UTF-8): converted from the
 * system's set once. */
static const char *tr8(enum io_msg id)
{
    static char *cache[MSG_COUNT];
    if (id >= MSG_COUNT)
        return "";
    if (!cache[id])
        cache[id] = zt_path_from_dos(tr(id));
    return cache[id] ? cache[id] : english[id];
}

/* An engine message (English, shared with the command line) in the user's
 * language when the catalog has it. */
static const char *tr_message(const char *m, char *buf, int len)
{
    static const struct { const char *en; enum io_msg id; } fixed[] = {
        { "File cannot be optimized any further", MSG_E_NOGAIN },
        { "Can't open the file", MSG_E_OPEN },
        { "File is neither PNG, GIF nor JPEG", MSG_E_TYPE },
        { "Reverted to original", MSG_E_REVERTED },
        { "Stopped", MSG_E_STOPPED },
    };
    static const char opt[] = "Optimized successfully with ";
    unsigned i;
    for (i = 0; i < sizeof(fixed) / sizeof(fixed[0]); i++)
        if (!strcmp(m, fixed[i].en))
            return tr(fixed[i].id);
    if (!strncmp(m, opt, sizeof(opt) - 1)) {
        snprintf(buf, len, tr(MSG_E_OPTIMIZED), m + sizeof(opt) - 1);
        return buf;
    }
    return m;
}

static io_queue q;
static Object *app, *win, *table, *pages, *summary, *again_b, *stop_b, *lossy_item, *drop, *menustrip;
static char **pending;           /* names from drops, until the main loop queues them */
static int npending, ndroplost;
#define MAXPENDING 256

/* --- display ---------------------------------------------------------- */

static void human(LONG n, char *buf, int len)
{
    if (n < 1024)
        snprintf(buf, len, "%ld B", (long)n);
    else if (n < 1024 * 1024)
        snprintf(buf, len, "%.1f KiB", n / 1024.0);
    else
        snprintf(buf, len, "%.1f MiB", n / (1024.0 * 1024.0));
}

static const char *state_text(const io_job *j)
{
    switch (j->state) {
    case IO_WAITING: return tr8(MSG_ST_WAITING);
    case IO_RUNNING: return tr8(j->cancelled ? MSG_ST_STOPPING : MSG_ST_WORKING);
    case IO_OPTIMIZED: return tr8(MSG_ST_OPTIMIZED);
    case IO_NOGAIN: return tr8(MSG_ST_OPTIMAL);
    default: return tr8(j->cancelled || !strcmp(j->message, "Stopped") ? MSG_ST_STOPPED : MSG_ST_ERROR);
    }
}

/* The name for the table: the file part converted from the system's set to
 * UTF-8 (zt_path_from_dos; a byte that is no character there shows as
 * U+FFFD), controls (and ESC, NList's format introducer) and C1 controls
 * shown as '?'. */
static void display_name(const char *path, char *out, int len)
{
    char *u = zt_path_from_dos(FilePart((STRPTR)path));
    const unsigned char *s = (const unsigned char *)(u ? u : "?");
    int i = 0;
    while (*s && i < len - 1) {
        if (*s < 32 || *s == 127) {
            out[i++] = '?';
            s++;
        } else if (s[0] == 0xc2 && s[1] >= 0x80 && s[1] < 0xa0) {
            out[i++] = '?';
            s += 2;
        } else {
            /* whole sequences only */
            int k = *s < 0x80 ? 1 : *s < 0xe0 ? 2 : *s < 0xf0 ? 3 : 4, m;
            if (i + k > len - 1)
                break;
            for (m = 0; m < k && s[m]; m++)
                out[i++] = s[m];
            s += m;
        }
    }
    out[i] = 0;
    zt_free(u);
}

/* The texts of a row: Status, Size, Saved, Original size, Best tool, File.
 * The format (make_layout) names the columns shown, with COL=: the ones the
 * Show columns menu has on, then File last, so that NList gives it the width
 * the others leave; MUIA_NList_Columns shows File first. Only BAR, P= and COL=
 * are used: NList's format parser on 64-bit AROS stores its other options in
 * the wrong fields (struct parse_format in NList_func3.c has LONG switches
 * where ReadArgs writes IPTR; the first three fields are pointers). */
enum { C_STATUS, C_SIZE, C_SAVED, C_ORIGINAL, C_TOOL, C_FILE };

static void columns(void *ctx, APTR entry, char **col)
{
    static char name[512], size[32], saving[32], state[32], original[32], tool[80];
    io_job *j = entry;
    (void)ctx;
    if (!j) {
        col[C_STATUS] = (char *)tr8(MSG_COL_STATUS);
        col[C_SIZE] = (char *)tr8(MSG_COL_SIZE);
        col[C_SAVED] = (char *)tr8(MSG_COL_SAVED);
        col[C_ORIGINAL] = (char *)tr8(MSG_COL_ORIGINAL);
        col[C_TOOL] = (char *)tr8(MSG_COL_TOOL);
        col[C_FILE] = (char *)tr8(MSG_COL_FILE);
        return;
    }
    if (j->size_original > 0)
        human(j->size_original, original, sizeof(original));
    else
        original[0] = 0;
    if (j->state != IO_FAILED && (j->tool_smallest[0] || j->tool_ratio[0]))
        io_job_besttool(j, tool, sizeof(tool));
    else
        tool[0] = 0;
    display_name(j->path, name, sizeof(name));
    snprintf(state, sizeof(state), "%s", state_text(j));
    if (j->size_best > 0)
        human(j->size_best, size, sizeof(size));
    else
        size[0] = 0;
    /* Job.m percentOptimized: nothing while early in the first run. */
    if (j->size_original > 0 && (j->state == IO_OPTIMIZED || j->state == IO_NOGAIN ||
                                 (j->state == IO_RUNNING && j->size_best < j->size_input))) {
        double p = 100.0 - 100.0 * j->size_best / j->size_original;
        snprintf(saving, sizeof(saving), "%.1f%%", p < 0 ? 0.0 : p);
    } else
        saving[0] = 0;
    col[C_STATUS] = state;
    col[C_SIZE] = size;
    col[C_SAVED] = saving;
    col[C_ORIGINAL] = original;
    col[C_TOOL] = tool;
    col[C_FILE] = name;
}

static char column_format[200];
static signed char column_order[8];

static void make_layout(const io_settings *s)
{
    static const struct { int col, on_off; const char *opt; } all[] = {
        { C_STATUS, -1, "BAR" },
        { C_ORIGINAL, offsetof(io_settings, col_original), "BAR P=\33r" },
        { C_SIZE, offsetof(io_settings, col_size), "BAR P=\33r" },
        { C_SAVED, offsetof(io_settings, col_savings), "BAR P=\33r" },
        { C_TOOL, offsetof(io_settings, col_tool), "BAR" },
    };
    unsigned i;
    int n = 0;
    size_t len = 0;
    /* MUIA_NList_Columns names the columns by their COL= numbers: File
     * first, then the others in the order of the format */
    column_order[n++] = C_FILE;
    for (i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
        if (all[i].on_off >= 0 && !*(const int *)((const char *)s + all[i].on_off))
            continue;
        len += snprintf(column_format + len, sizeof(column_format) - len, "COL=%d %s,", all[i].col, all[i].opt);
        column_order[n++] = (signed char)all[i].col;
    }
    snprintf(column_format + len, sizeof(column_format) - len, "COL=%d BAR", C_FILE);
    column_order[n] = -1;
}

static LONG row_of(io_job *j)
{
    ULONG i, n = zk_table_count(table);
    for (i = 0; i < n; i++)
        if (zk_table_row(table, i) == j)
            return i;
    return -1;
}

/* The line below the table. No row selected: the whole queue, as bytes saved
 * out of the bytes the files had ("2 files, saved 11.4 KiB (51.6%)").
 * A row selected: that file's sizes and tool; its name and state are in the
 * row. Empty queue: the line is hidden (the drop area says what to do). */
static void update_summary(void)
{
    static char text[300];
    io_job *j;
    LONG active = zk_table_active(table);
    long long orig = 0, now = 0;
    int n = 0, busy = 0, files = 0;
    set(summary, MUIA_ShowMe, q.head != NULL);
    if (!q.head)
        return;
    if (active >= 0 && (j = zk_table_row(table, active))) {
        char a[32], b[32], tools[80];
        if (!strcmp(j->message, "Reverted to original")) {
            set(summary, MUIA_Text_Contents, (IPTR)tr(MSG_E_REVERTED));
            return;
        }
        if ((j->state == IO_OPTIMIZED || j->state == IO_NOGAIN) && j->size_original > 0) {
            human(j->size_original, a, sizeof(a));
            human(j->size_best, b, sizeof(b));
            io_job_besttool(j, tools, sizeof(tools));
            snprintf(text, sizeof(text), "%s -> %s (-%.1f%%)%s%s", a, b,
                     100.0 - 100.0 * j->size_best / j->size_original, tools[0] ? ", " : "", tools);
        } else {
            char b[220];
            snprintf(text, sizeof(text), "%s", tr_message(j->message, b, sizeof(b)));
        }
        set(summary, MUIA_Text_Contents, (IPTR)text);
        return;
    }
    for (j = q.head; j; j = j->next) {
        files++;
        if (j->running || j->state == IO_WAITING)
            busy++;
        if ((j->state == IO_OPTIMIZED || j->state == IO_NOGAIN) && j->size_original > 0) {
            orig += j->size_original;
            now += j->size_best;
            n++;
        }
    }
    if (!n)
        snprintf(text, sizeof(text), tr(MSG_SUM_FILES), files);
    else {
        char a[32];
        human((LONG)(orig - now), a, sizeof(a));
        snprintf(text, sizeof(text), tr(MSG_SUM_SAVED), files, a, 100.0 * (orig - now) / orig);
    }
    if (busy)
        strncat(text, tr(MSG_SUM_BUSY), sizeof(text) - strlen(text) - 1);
    set(summary, MUIA_Text_Contents, (IPTR)text);
}

static int finished(const io_job *j);

static void update_buttons(void)
{
    int busy = io_queue_busy(&q), done = 0;
    io_job *j;
    for (j = q.head; j; j = j->next)
        if (finished(j))
            done = 1;
    set(again_b, MUIA_Disabled, !done);
    set(stop_b, MUIA_Disabled, !busy);
}

static void changed(io_job *j, void *data)
{
    LONG pos;
    (void)data;
    if (!j->ui)
        return;
    if ((pos = row_of(j)) >= 0)
        zk_table_redraw(table, pos);
    update_summary();
}

static void added(io_job *j, void *data)
{
    (void)data;
    if (j->ui)
        return;
    j->ui = (void *)1;
    zk_table_append(table, (APTR *)&j, 1);
    set(pages, MUIA_Group_ActivePage, 1);
}

static void queue_names(char **names, int n)
{
    int i;
    for (i = 0; i < n; i++)
        io_queue_add_tree(&q, names[i], added, NULL);
    io_queue_step(&q);
    update_summary();
    update_buttons();
}

/* --- drops, Workbench arguments, ASL ------------------------------------ */

static int lockpath(BPTR lock, const char *name, char *out, int len)
{
    if (!lock || !NameFromLock(lock, (STRPTR)out, len))
        return 0;
    if (name && name[0] && !AddPart((STRPTR)out, (STRPTR)name, len))
        return 0;
    return 1;
}

AROS_UFH3S(void, drop_func,
    AROS_UFHA(struct Hook *, hook, A0),
    AROS_UFHA(Object *, obj, A2),
    AROS_UFHA(struct AppMessage **, pmsg, A1))
{
    AROS_USERFUNC_INIT
    struct AppMessage *am = *pmsg;
    LONG i;
    (void)hook;
    (void)obj;
    /* Copy and return: Zune replies right after this hook and Wanderer waits
     * for that reply. The files are queued in the main loop. */
    for (i = 0; i < am->am_NumArgs; i++) {
        char p[1024];
        if (npending < MAXPENDING &&
            lockpath(am->am_ArgList[i].wa_Lock, (char *)am->am_ArgList[i].wa_Name, p, sizeof(p)) &&
            (pending[npending] = strdup(p)))
            npending++;
        else
            ndroplost++;
    }
    DoMethod(app, MUIM_Application_ReturnID, ID_DROP);
    AROS_USERFUNC_EXIT
}
static struct Hook drop_hook;

/* A name from the command line made absolute, so that the job does not
 * depend on the drawer the program was started in: the object's own full
 * name, or, for a name that does not exist (a file whose save was cut short
 * leaves only name.io-old), the current drawer's full name with the name
 * added. NULL when neither can be had: the caller says which name was
 * left out. The bytes of the name stay as they are. */
static char *absolute(const char *name)
{
    char buf[1024];
    BPTR l = Lock((STRPTR)name, SHARED_LOCK);
    if (l) {
        int ok = NameFromLock(l, (STRPTR)buf, sizeof(buf));
        UnLock(l);
        return ok ? strdup(buf) : NULL;
    }
    if (strchr(name, ':'))
        return strdup(name);
    l = Lock((STRPTR)"", SHARED_LOCK);
    if (l && lockpath(l, name, buf, sizeof(buf))) {
        UnLock(l);
        return strdup(buf);
    }
    if (l)
        UnLock(l);
    return NULL;
}

/* Names that could not be made full paths, for one message after a batch. */
static char lost_names[300];
static int nlost;

static void lost(const char *name)
{
    size_t k = strlen(lost_names);
    nlost++;
    if (k < sizeof(lost_names) - 8)
        snprintf(lost_names + k, sizeof(lost_names) - k, "%s%s", k ? ", " : "", FilePart((STRPTR)name));
}

static void take_pending(void)
{
    int i;
    queue_names(pending, npending);
    for (i = 0; i < npending; i++)
        free(pending[i]);
    npending = 0;
    if (ndroplost) {
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), tr(MSG_REQ_DROPLOST), (long)ndroplost);
        ndroplost = 0;
    }
    if (nlost) {
        /* the names as DOS gave them: the requester draws the system's set */
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), tr(MSG_REQ_LOST), (long)nlost, (IPTR)lost_names);
        nlost = 0;
        lost_names[0] = 0;
    }
}

static void add_files(void)
{
    struct FileRequester *fr = MUI_AllocAslRequestTags(ASL_FileRequest,
                                                       ASLFR_TitleText, (IPTR)tr(MSG_ASL_TITLE),
                                                       ASLFR_DoMultiSelect, TRUE,
                                                       ASLFR_DoPatterns, TRUE,
                                                       ASLFR_InitialPattern, (IPTR)"#?.(png|jpg|jpeg|gif|svg)",
                                                       TAG_DONE);
    LONG i;
    if (!fr)
        return;
    set(app, MUIA_Application_Sleep, TRUE);
    /* Each file's full path from the lock ASL gives with it (the lock of
     * its drawer, as a drop from Wanderer gives one), never fr_Drawer's text,
     * which is relative when the requester was opened in the current
     * drawer. A name whose full path cannot be had is left out and named. */
    if (MUI_AslRequestTags(fr, ASLFR_Window, (IPTR)_window(win), TAG_DONE)) {
        char p[1024];
        if (fr->fr_NumArgs > 0 && fr->fr_ArgList) {
            for (i = 0; i < fr->fr_NumArgs && npending < MAXPENDING; i++) {
                struct WBArg *a = &fr->fr_ArgList[i];
                if (lockpath(a->wa_Lock, (char *)a->wa_Name, p, sizeof(p)) && (pending[npending] = strdup(p)))
                    npending++;
                else
                    lost((char *)a->wa_Name);
            }
        } else if (fr->fr_File[0]) {
            BPTR l = Lock((STRPTR)fr->fr_Drawer, SHARED_LOCK);
            if (lockpath(l, fr->fr_File, p, sizeof(p)) && (pending[npending] = strdup(p)))
                npending++;
            else
                lost(fr->fr_File);
            if (l)
                UnLock(l);
        }
    }
    set(app, MUIA_Application_Sleep, FALSE);
    MUI_FreeAslRequest(fr);
    take_pending();
}

/* --- actions ------------------------------------------------------------ */

static int finished(const io_job *j)
{
    return !j->running && (j->state == IO_OPTIMIZED || j->state == IO_NOGAIN || j->state == IO_FAILED);
}

static void again_all(void)
{
    io_job *j;
    for (j = q.head; j; j = j->next)
        if (finished(j))
            io_queue_again(j);
    io_queue_step(&q);
    update_buttons();
}

/* The window's Again (button and menu): the selected rows, or every finished
 * file when none is selected (ImageOptim's FilesController does the same). */
static void again_window(void)
{
    LONG pos = -1;
    int any = 0;
    while ((pos = zk_table_next_selected(table, pos)) >= 0) {
        io_job *j = zk_table_row(table, pos);
        any = 1;
        if (j && finished(j))
            io_queue_again(j);
    }
    if (!any) {
        again_all();
        return;
    }
    io_queue_step(&q);
    update_buttons();
}

static void delete_rows(int completed_only)
{
    LONG i;
    zk_table_quiet(table, 1);
    for (i = (LONG)zk_table_count(table) - 1; i >= 0; i--) {
        io_job *j = zk_table_row(table, i);
        int pick = completed_only ? (j->state == IO_OPTIMIZED || j->state == IO_NOGAIN)
                                  : zk_table_is_selected(table, i);
        if (pick && !j->running) {
            zk_table_remove(table, i);
            io_queue_remove(&q, j);
        }
    }
    zk_table_quiet(table, 0);
    if (!zk_table_count(table))
        set(pages, MUIA_Group_ActivePage, 0);
    update_summary();
    update_buttons();
}

/* ImageOptim's Show in Finder (menu, context menu, double click): the drawers
 * of the selected rows (the active row when none is selected) opened by the
 * Workbench program (workbench.library OpenWorkbenchObjectA). Selecting the
 * file in it is not offered by AROS's workbench.library
 * (MakeWorkbenchObjectVisibleA does nothing), so the drawer is opened. */
static void open_drawer_of(LONG pos, char done[][512], int *ndone, int *failed)
{
    char p[512];
    io_job *j = zk_table_row(table, pos);
    int k;
    if (!j)
        return;
    snprintf(p, sizeof(p), "%s", j->path);
    *PathPart((STRPTR)p) = 0;
    for (k = 0; k < *ndone; k++)
        if (!strcmp(done[k], p))
            return;
    if (*ndone == 8)                 /* enough windows for one click */
        return;
    snprintf(done[(*ndone)++], 512, "%s", p);
    if (!WorkbenchBase || !OpenWorkbenchObjectA((STRPTR)p, NULL))
        (*failed)++;
}

static void show_drawers(void)
{
    char done[8][512];
    int ndone = 0, failed = 0;
    LONG pos = -1;
    if (zk_table_selected_count(table))
        while ((pos = zk_table_next_selected(table, pos)) >= 0)
            open_drawer_of(pos, done, &ndone, &failed);
    else if ((pos = zk_table_active(table)) >= 0)
        open_drawer_of(pos, done, &ndone, &failed);
    if (failed)
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), tr(WorkbenchBase ? MSG_REQ_NODRAWER : MSG_REQ_NOWBLIB));
}

/* ImageOptim's Revert: the selected rows (the active one when none is
 * selected) get their kept originals back (Keep originals). */
static void revert_one(io_job *j, int *done, int *none, int *busy, char *why, int wlen)
{
    int r;
    if (!j)
        return;
    r = io_job_revert(j);
    if (r > 0)
        (*done)++;
    else if (r == 0)
        (*none)++;
    else if (r == IO_SAVE_BUSY)
        (*busy)++;
    else if (!why[0])
        snprintf(why, wlen, "%s", j->message);
}

static void revert_rows(void)
{
    LONG pos = -1;
    int done = 0, none = 0, busy = 0;
    char why[200] = "";
    if (zk_table_selected_count(table))
        while ((pos = zk_table_next_selected(table, pos)) >= 0)
            revert_one(zk_table_row(table, pos), &done, &none, &busy, why, sizeof(why));
    else if ((pos = zk_table_active(table)) >= 0)
        revert_one(zk_table_row(table, pos), &done, &none, &busy, why, sizeof(why));
    update_summary();
    update_buttons();
    if (why[0])
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), "%s", (IPTR)why);
    else if (busy)
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), tr(MSG_REQ_REVERT_BUSY));
    else if (!done)
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), tr(MSG_REQ_NOTKEPT));
    (void)none;
}

/* --- clipboard, Quick Look, columns ------------------------------------ */

static void clip_message(int e)
{
    char why[100];
    switch (e) {
    case CLIP_OK: return;
    case CLIP_E_NODT: MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), "%s", (IPTR)tr(MSG_REQ_NODT)); break;
    case CLIP_E_MEM: MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), "%s", (IPTR)tr(MSG_REQ_MEM)); break;
    case CLIP_E_EMPTY: MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), "%s", (IPTR)tr(MSG_REQ_PASTE_EMPTY)); break;
    case CLIP_E_WRITE:
        Fault(IoErr(), NULL, (STRPTR)why, sizeof(why));
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), tr(MSG_REQ_WRITE), (IPTR)why);
        break;
    case CLIP_E_KEPT:
        Fault(IoErr(), NULL, (STRPTR)why, sizeof(why));
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), tr(MSG_REQ_KEPT), (IPTR)why, (IPTR)clip_kept_name());
        break;
    default: MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), "%s", (IPTR)tr(MSG_REQ_CLIP)); break;
    }
}

/* The selected rows, or the active one when none is selected. */
static LONG next_target(LONG pos)
{
    if (zk_table_selected_count(table))
        return zk_table_next_selected(table, pos);
    return pos < 0 ? zk_table_active(table) : -1;
}

static void select_all(void)
{
    zk_table_select(table, -1, 1);
    update_summary();
}

/* Copy: the picture of the first target row, as a 24-bit ILBM (what AROS
 * Capture puts there). ImageOptim for macOS copies the file names; on AROS
 * the picture is what other programs can paste. */
static void copy_picture(void)
{
    LONG pos = next_target(-1);
    io_job *j = pos >= 0 ? zk_table_row(table, pos) : NULL;
    if (!j)
        return;
    set(app, MUIA_Application_Sleep, TRUE);
    {
        int e = clip_put_picture_file(j->path);
        set(app, MUIA_Application_Sleep, FALSE);
        clip_message(e);
    }
}

static const char *mime_of(const io_job *j)
{
    switch (j->type) {
    case IO_TYPE_PNG: return "image/png";
    case IO_TYPE_JPEG: return "image/jpeg";
    case IO_TYPE_GIF: return "image/gif";
    case IO_TYPE_SVG: return "image/svg+xml";
    default: return NULL;
    }
}

/* MyTableView copyAsDataURI: finished files of up to 100000 bytes, 1000000
 * in all, one data: URL per line. */
static void copy_dataurl(void)
{
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *out = NULL;
    long len = 0, total = 0;
    LONG pos = -1;
    while ((pos = next_target(pos)) >= 0) {
        io_job *j = zk_table_row(table, pos);
        const char *mime;
        UBYTE *data;
        LONG n;
        BPTR fh;
        char *o;
        long need, i;
        if (!j || j->running || (j->state != IO_OPTIMIZED && j->state != IO_NOGAIN) || !(mime = mime_of(j)) ||
            j->size_best <= 0 || j->size_best > 100000)
            continue;
        if ((total += j->size_best) > 1000000)
            break;
        if (!(data = malloc(j->size_best)))
            break;
        n = -1;
        if ((fh = Open((STRPTR)j->path, MODE_OLDFILE))) {
            n = Read(fh, data, j->size_best);
            Close(fh);
        }
        need = len + 40 + (n + 2) / 3 * 4;
        if (n <= 0 || !(o = realloc(out, need))) {
            free(data);
            continue;
        }
        out = o;
        len += sprintf(out + len, "%sdata:%s;base64,", len ? "\n" : "", mime);
        for (i = 0; i < n; i += 3) {
            ULONG v = (ULONG)data[i] << 16 | (i + 1 < n ? (ULONG)data[i + 1] << 8 : 0) | (i + 2 < n ? data[i + 2] : 0);
            out[len++] = b64[v >> 18 & 63];
            out[len++] = b64[v >> 12 & 63];
            out[len++] = i + 1 < n ? b64[v >> 6 & 63] : '=';
            out[len++] = i + 2 < n ? b64[v & 63] : '=';
        }
        out[len] = 0;
        free(data);
    }
    if (!len)
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), "%s", (IPTR)tr(MSG_REQ_DATAURL));
    else
        clip_message(clip_put_text(out, len));
    free(out);
}

/* Paste: a picture (from AROS Capture, MultiView or any program that puts an
 * ILBM there) is saved as a PNG file the user names and then optimized;
 * text is taken as file or drawer names, one per line. */
static char paste_drawer[512] = "SYS:Pictures";

static void paste_picture(void)
{
    struct FileRequester *fr;
    struct DateStamp ds;
    struct ClockData cd;
    char file[64], path[1024];
    BPTR l;
    int e;
    DateStamp(&ds);
    Amiga2Date(ds.ds_Days * 86400 + ds.ds_Minute * 60 + ds.ds_Tick / TICKS_PER_SECOND, &cd);
    snprintf(file, sizeof(file), "Pasted-%04d%02d%02d-%02d%02d%02d.png", cd.year, cd.month, cd.mday, cd.hour,
             cd.min, cd.sec);
    if ((l = Lock((STRPTR)paste_drawer, SHARED_LOCK)))
        UnLock(l);
    else
        paste_drawer[0] = 0;
    if (!(fr = MUI_AllocAslRequestTags(ASL_FileRequest, ASLFR_TitleText, (IPTR)tr(MSG_ASL_PASTE),
                                       ASLFR_DoSaveMode, TRUE, ASLFR_InitialDrawer, (IPTR)paste_drawer,
                                       ASLFR_InitialFile, (IPTR)file, TAG_DONE)))
        return;
    set(app, MUIA_Application_Sleep, TRUE);
    if (MUI_AslRequestTags(fr, ASLFR_Window, (IPTR)_window(win), TAG_DONE) && fr->fr_File[0]) {
        snprintf(paste_drawer, sizeof(paste_drawer), "%s", fr->fr_Drawer);
        snprintf(path, sizeof(path), "%s", fr->fr_Drawer);
        if (AddPart((STRPTR)path, (STRPTR)fr->fr_File, sizeof(path))) {
            int go = 1;
            if ((l = Lock((STRPTR)path, SHARED_LOCK))) {
                UnLock(l);
                go = MUI_Request(app, win, 0, "ImageOptim", tr(MSG_REQ_REPLACE_BTN), tr(MSG_REQ_EXISTS),
                                 (IPTR)FilePart((STRPTR)path)) == 1;
            }
            if (go) {
                e = clip_get_picture_png(path);
                if (e == CLIP_OK) {
                    char *a = absolute(path);
                    if (a && npending < MAXPENDING)
                        pending[npending++] = a;
                    else
                        free(a);
                } else
                    clip_message(e);
            }
        }
    }
    set(app, MUIA_Application_Sleep, FALSE);
    MUI_FreeAslRequest(fr);
    take_pending();
}

static void paste_names(void)
{
    char *text = clip_get_text(), *line, *next;
    int found = 0;
    /* Text that is not a name ("data:...", "Work2:..." of a volume that is
     * not there) must not bring up DOS's "insert volume" requester. */
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR oldwin = me->pr_WindowPtr;
    me->pr_WindowPtr = (APTR)-1;
    for (line = text; line && *line; line = next) {
        char *end;
        BPTR l;
        if ((next = strchr(line, '\n')))
            *next++ = 0;
        else
            next = line + strlen(line);
        while (*line == ' ' || *line == '\t' || *line == '"')
            line++;
        end = line + strlen(line);
        while (end > line && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '"'))
            *--end = 0;
        if (!*line || !(l = Lock((STRPTR)line, SHARED_LOCK)))
            continue;
        UnLock(l);
        found++;
        if (npending < MAXPENDING && (pending[npending] = absolute(line)))
            npending++;
    }
    me->pr_WindowPtr = oldwin;
    free(text);
    if (!found)
        clip_message(CLIP_E_EMPTY);
    else
        take_pending();
}

static void paste(void)
{
    switch (clip_kind()) {
    case CLIP_PICTURE: paste_picture(); break;
    case CLIP_TEXT: paste_names(); break;
    default: clip_message(CLIP_E_EMPTY); break;
    }
}

/* ImageOptim's Quick Look: the picture shown by MultiView, for the target rows
 * (at most four windows at a time). */
static void quick_look(void)
{
    LONG pos = -1;
    int shown = 0, failed = 0;
    while (shown < 4 && (pos = next_target(pos)) >= 0) {
        io_job *j = zk_table_row(table, pos);
        char cmd[1200];
        const char *s;
        int k;
        BPTR in, out;
        if (!j)
            continue;
        /* the name quoted for ReadArgs: * and " escaped with * */
        k = snprintf(cmd, sizeof(cmd), "SYS:Utilities/MultiView \"");
        for (s = j->path; *s && k < (int)sizeof(cmd) - 4; s++) {
            if (*s == '*' || *s == '"')
                cmd[k++] = '*';
            cmd[k++] = *s;
        }
        cmd[k++] = '"';
        cmd[k] = 0;
        in = Open((STRPTR)"NIL:", MODE_OLDFILE);
        out = Open((STRPTR)"NIL:", MODE_NEWFILE);
        if (in && out && SystemTags((STRPTR)cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, SYS_Asynch, TRUE,
                                    TAG_DONE) != -1)
            shown++;
        else {
            if (in) Close(in);
            if (out) Close(out);
            failed = 1;
            break;
        }
    }
    if (failed)
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), "%s", (IPTR)tr(MSG_REQ_NOVIEWER));
}

/* Show columns: the menu's checkmarks into the settings, the table and the
 * saved settings (ImageOptim keeps them too). The rest of the saved
 * settings stays as saved: the window's Lossy item is not saved. */
static Object *column_item(ULONG id)
{
    return menustrip ? (Object *)DoMethod(menustrip, MUIM_FindUData, id) : NULL;
}

static int item_checked(ULONG id)
{
    Object *o = column_item(id);
    IPTR v = 0;
    if (o)
        get(o, MUIA_Menuitem_Checked, &v);
    return v != 0;
}

static void show_columns(void)
{
    io_settings saved;
    q.set.col_original = item_checked(ID_COL_ORIGINAL);
    q.set.col_size = item_checked(ID_COL_SIZE);
    q.set.col_savings = item_checked(ID_COL_SAVINGS);
    q.set.col_tool = item_checked(ID_COL_TOOL);
    make_layout(&q.set);
    SetAttrs(table, MUIA_NList_Format, (IPTR)column_format, TAG_DONE);
    SetAttrs(table, MUIA_NList_Columns, (IPTR)column_order, TAG_DONE);
    io_settings_default(&saved);
    io_prefs_load(&saved);
    saved.col_original = q.set.col_original;
    saved.col_size = q.set.col_size;
    saved.col_savings = q.set.col_savings;
    saved.col_tool = q.set.col_tool;
    io_prefs_save(&saved, 1);
}

static void check_column_items(void)
{
    static const struct { ULONG id; size_t off; } items[] = {
        { ID_COL_ORIGINAL, offsetof(io_settings, col_original) },
        { ID_COL_SIZE, offsetof(io_settings, col_size) },
        { ID_COL_SAVINGS, offsetof(io_settings, col_savings) },
        { ID_COL_TOOL, offsetof(io_settings, col_tool) },
    };
    unsigned i;
    for (i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        Object *o = column_item(items[i].id);
        if (o)
            set(o, MUIA_Menuitem_Checked, *(int *)((char *)&q.set + items[i].off) != 0);
    }
}

/* Menu labels: catalog IDs in nm_Label until set_menu_texts() puts the texts
 * in (MSG_COUNT + 1 marks none). */
#define ML(id) ((STRPTR)(IPTR)((id) + 1))
static struct NewMenu row_menu[] = {
    { NM_TITLE, ML(MSG_ROW_MENU), 0, 0, 0, 0 },
    { NM_ITEM, ML(MSG_MENU_SHOW), 0, 0, 0, (APTR)ID_SHOW },
    { NM_ITEM, ML(MSG_MENU_QUICKLOOK), 0, 0, 0, (APTR)ID_QUICKLOOK },
    { NM_ITEM, ML(MSG_MENU_AGAIN), 0, 0, 0, (APTR)ID_AGAIN },
    { NM_ITEM, ML(MSG_MENU_REVERT), 0, 0, 0, (APTR)ID_REVERT },
    { NM_ITEM, ML(MSG_MENU_COPY), 0, 0, 0, (APTR)ID_COPY },
    { NM_ITEM, NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM, ML(MSG_MENU_DELETE), 0, 0, 0, (APTR)ID_DELETE },
    { NM_END, NULL, 0, 0, 0, 0 }
};

static void set_menu_texts(struct NewMenu *m)
{
    for (; m->nm_Type != NM_END; m++)
        if (m->nm_Label != NM_BARLABEL && (IPTR)m->nm_Label <= MSG_COUNT)
            m->nm_Label = (STRPTR)tr((enum io_msg)((IPTR)m->nm_Label - 1));
}

static void row_chosen(void *ctx, IPTR id)
{
    (void)ctx;
    DoMethod(app, MUIM_Application_ReturnID, id);
}

/* --- settings ------------------------------------------------------------
 * After ImageOptim's Preferences (PrefsController.xib): General, then one page
 * per format with its quality, its tools and, for JPEG and PNG, its metadata
 * switch. Save writes ENVARC: and ENV:, Use ENV: only (io_prefs.h); both apply
 * to the next run, a running file keeps the settings it started with. The
 * Lossy menu item and the checkbox here show the same value. */

static Object *pwin, *p_save, *p_use, *p_cancel, *p_lossy, *p_level, *p_jobs, *p_dates, *p_keeporig, *p_lowpri, *p_jq, *p_jstrip, *p_jopt, *p_jtran, *p_guetzli,
    *p_pq, *p_pstrip, *p_zopfli, *p_oxi, *p_adv, *p_crush, *p_gq, *p_gifsicle, *p_svg;

static Object *checkline(Object **o, const char *label)
{
    return HGroup,
        Child, (IPTR)(*o = MUI_MakeObject(MUIO_Checkmark, (IPTR)label)),
        Child, (IPTR)LLabel1(label),
        Child, (IPTR)HSpace(0),
    End;
}

static Object *slider(Object **o, int lo, int hi)
{
    return *o = SliderObject,
        MUIA_Numeric_Min, lo,
        MUIA_Numeric_Max, hi,
        MUIA_CycleChain, 1,
    End;
}

static Object *hint(const char *text)
{
    return TextObject,
        MUIA_Text_Contents, (IPTR)text,
        MUIA_Font, MUIV_Font_Tiny,
    End;
}

static const char *ptitles[] = { NULL, "JPEG", "PNG", "GIF", "SVG", NULL };

static Object *prefs_window(void)
{
    ptitles[0] = tr(MSG_TAB_GENERAL);
    return WindowObject,
        MUIA_Window_Title, (IPTR)tr(MSG_PREFS_TITLE),
        MUIA_Window_ID, MAKE_ID('I','O','P','R'),
        WindowContents, (IPTR)VGroup,
            Child, (IPTR)RegisterGroup(ptitles),
                MUIA_Register_Frame, TRUE,
                Child, (IPTR)VGroup,
                    Child, (IPTR)checkline(&p_lossy, tr(MSG_P_LOSSY)),
                    Child, (IPTR)hint(tr(MSG_P_LOSSY_HINT)),
                    Child, (IPTR)ColGroup(2),
                        Child, (IPTR)Label1(tr(MSG_P_LEVEL)),
                        Child, (IPTR)HGroup,
                            Child, (IPTR)Label1(tr(MSG_P_FAST)),
                            Child, (IPTR)slider(&p_level, 0, 6),
                            Child, (IPTR)Label1(tr(MSG_P_INSANE)),
                        End,
                        Child, (IPTR)Label1(tr(MSG_P_JOBS)),
                        Child, (IPTR)slider(&p_jobs, 1, 8),
                    End,
                    Child, (IPTR)checkline(&p_dates, tr(MSG_P_DATES)),
                    Child, (IPTR)checkline(&p_keeporig, tr(MSG_P_KEEPORIG)),
                    Child, (IPTR)hint(tr(MSG_P_KEEPORIG_HINT)),
                    Child, (IPTR)checkline(&p_lowpri, tr(MSG_P_LOWPRI)),
                    Child, (IPTR)hint(tr(MSG_P_LOWPRI_HINT)),
                    Child, (IPTR)VSpace(0),
                End,
                Child, (IPTR)VGroup,
                    Child, (IPTR)ColGroup(2),
                        Child, (IPTR)Label1(tr(MSG_P_MAXQ)),
                        Child, (IPTR)slider(&p_jq, 50, 99),
                    End,
                    Child, (IPTR)hint(tr(MSG_P_LOSSY_ONLY)),
                    Child, (IPTR)checkline(&p_jstrip, tr(MSG_P_STRIP_JPEG)),
                    Child, (IPTR)checkline(&p_jopt, "JPEGOptim"),
                    Child, (IPTR)checkline(&p_jtran, "Jpegtran"),
                    Child, (IPTR)checkline(&p_guetzli, tr(MSG_P_GUETZLI)),
                    Child, (IPTR)hint(tr(MSG_P_GUETZLI_HINT)),
                    Child, (IPTR)VSpace(0),
                End,
                Child, (IPTR)VGroup,
                    Child, (IPTR)ColGroup(2),
                        Child, (IPTR)Label1(tr(MSG_P_MINQ)),
                        Child, (IPTR)slider(&p_pq, 40, 100),
                    End,
                    Child, (IPTR)hint(tr(MSG_P_LOSSY_ONLY)),
                    Child, (IPTR)checkline(&p_pstrip, tr(MSG_P_STRIP_PNG)),
                    Child, (IPTR)checkline(&p_zopfli, "Zopfli"),
                    Child, (IPTR)checkline(&p_oxi, "OxiPNG"),
                    Child, (IPTR)checkline(&p_adv, "AdvPNG"),
                    Child, (IPTR)checkline(&p_crush, "PNGCrush"),
                    Child, (IPTR)VSpace(0),
                End,
                Child, (IPTR)VGroup,
                    Child, (IPTR)ColGroup(2),
                        Child, (IPTR)Label1(tr(MSG_P_QUALITY)),
                        Child, (IPTR)slider(&p_gq, 40, 100),
                    End,
                    Child, (IPTR)hint(tr(MSG_P_LOSSY_ONLY)),
                    Child, (IPTR)checkline(&p_gifsicle, "Gifsicle"),
                    Child, (IPTR)VSpace(0),
                End,
                Child, (IPTR)VGroup,
                    Child, (IPTR)checkline(&p_svg, "svgcleaner"),
                    Child, (IPTR)VSpace(0),
                End,
            End,
            Child, (IPTR)HGroup,
                Child, (IPTR)(p_save = SimpleButton(tr(MSG_P_SAVE))),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(p_use = SimpleButton(tr(MSG_P_USE))),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(p_cancel = SimpleButton(tr(MSG_P_CANCEL))),
            End,
        End,
    End;
}

/* After the application exists: the buttons report to it. */
static void prefs_notify(void)
{
    DoMethod(pwin, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)app, 2, MUIM_Application_ReturnID,
             ID_PCANCEL);
    DoMethod(p_save, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2, MUIM_Application_ReturnID, ID_PSAVE);
    DoMethod(p_use, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2, MUIM_Application_ReturnID, ID_PUSE);
    DoMethod(p_cancel, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2, MUIM_Application_ReturnID, ID_PCANCEL);
    /* PrefsController.m: Guetzli and the JPEG metadata switch depend on each other. */
    DoMethod(p_guetzli, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)app, 2, MUIM_Application_ReturnID,
             ID_PGUETZLI);
    DoMethod(p_jstrip, MUIM_Notify, MUIA_Selected, FALSE, (IPTR)app, 2, MUIM_Application_ReturnID, ID_PJSTRIP);
    /* The qualities apply to lossy minification only (as in the original). */
    DoMethod(p_lossy, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)p_jq, 3, MUIM_Set, MUIA_Disabled,
             MUIV_NotTriggerValue);
    DoMethod(p_lossy, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)p_pq, 3, MUIM_Set, MUIA_Disabled,
             MUIV_NotTriggerValue);
    DoMethod(p_lossy, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)p_gq, 3, MUIM_Set, MUIA_Disabled,
             MUIV_NotTriggerValue);
}

static int getv(Object *o, ULONG attr)
{
    IPTR v = 0;
    get(o, attr, &v);
    return (int)v;
}

/* JpegTranStripAllSetByGuetzli of the settings window: kept beside the
 * checkboxes because no gadget shows it. */
static int pw_strip_by_guetzli;

/* PrefsController.m observeValueForKeyPath: Guetzli on raises the JPEG
 * quality to 85 and switches metadata stripping on (remembering that it did,
 * so that Guetzli off undoes it); stripping off switches Guetzli off. The
 * slowness warning comes once per start, as on the Mac. */
static void prefs_guetzli_changed(void)
{
    static int warned;
    if (getv(p_guetzli, MUIA_Selected)) {
        if (!warned) {
            warned = 1;
            MUI_Request(app, pwin, 0, "ImageOptim", tr(MSG_OK), "%s", (IPTR)tr(MSG_REQ_GUETZLI_SLOW));
        }
        if (getv(p_jq, MUIA_Numeric_Value) < 85)
            set(p_jq, MUIA_Numeric_Value, 85);
        if (!getv(p_jstrip, MUIA_Selected)) {
            pw_strip_by_guetzli = 1;
            nnset(p_jstrip, MUIA_Selected, TRUE);
        }
    } else if (getv(p_jstrip, MUIA_Selected) && pw_strip_by_guetzli) {
        pw_strip_by_guetzli = 0;
        nnset(p_jstrip, MUIA_Selected, FALSE);
    }
}

static void prefs_jstrip_off(void)
{
    if (getv(p_guetzli, MUIA_Selected)) {
        pw_strip_by_guetzli = 0;
        nnset(p_guetzli, MUIA_Selected, FALSE);
    }
}

static void prefs_show(const io_settings *s)
{
    pw_strip_by_guetzli = s->strip_by_guetzli;
    set(p_lossy, MUIA_Selected, s->lossy);
    set(p_jq, MUIA_Disabled, !s->lossy);
    set(p_pq, MUIA_Disabled, !s->lossy);
    set(p_gq, MUIA_Disabled, !s->lossy);
    set(p_level, MUIA_Numeric_Value, s->level);
    set(p_jobs, MUIA_Numeric_Value, s->jobs);
    set(p_dates, MUIA_Selected, s->preserve_dates);
    set(p_keeporig, MUIA_Selected, s->keep_originals);
    set(p_lowpri, MUIA_Selected, s->low_priority);
    set(p_jq, MUIA_Numeric_Value, s->jpeg_max_quality);
    set(p_jstrip, MUIA_Selected, s->strip_jpeg);
    set(p_jopt, MUIA_Selected, s->jpegoptim);
    set(p_jtran, MUIA_Selected, s->jpegtran);
    set(p_guetzli, MUIA_Selected, s->guetzli);
    set(p_pq, MUIA_Numeric_Value, s->png_min_quality);
    set(p_pstrip, MUIA_Selected, s->strip_png);
    set(p_zopfli, MUIA_Selected, s->zopfli);
    set(p_oxi, MUIA_Selected, s->oxipng);
    set(p_adv, MUIA_Selected, s->advpng);
    set(p_crush, MUIA_Selected, s->pngcrush);
    set(p_gq, MUIA_Numeric_Value, s->gif_quality);
    set(p_gifsicle, MUIA_Selected, s->gifsicle);
    set(p_svg, MUIA_Selected, s->svgcleaner);
}

static void prefs_read(io_settings *s)
{
    s->lossy = getv(p_lossy, MUIA_Selected) != 0;
    s->level = getv(p_level, MUIA_Numeric_Value);
    s->jobs = getv(p_jobs, MUIA_Numeric_Value);
    s->preserve_dates = getv(p_dates, MUIA_Selected) != 0;
    s->keep_originals = getv(p_keeporig, MUIA_Selected) != 0;
    s->low_priority = getv(p_lowpri, MUIA_Selected) != 0;
    s->jpeg_max_quality = getv(p_jq, MUIA_Numeric_Value);
    s->strip_jpeg = getv(p_jstrip, MUIA_Selected) != 0;
    s->jpegoptim = getv(p_jopt, MUIA_Selected) != 0;
    s->jpegtran = getv(p_jtran, MUIA_Selected) != 0;
    s->guetzli = getv(p_guetzli, MUIA_Selected) != 0;
    s->strip_by_guetzli = pw_strip_by_guetzli;
    s->png_min_quality = getv(p_pq, MUIA_Numeric_Value);
    s->strip_png = getv(p_pstrip, MUIA_Selected) != 0;
    s->zopfli = getv(p_zopfli, MUIA_Selected) != 0;
    s->oxipng = getv(p_oxi, MUIA_Selected) != 0;
    s->advpng = getv(p_adv, MUIA_Selected) != 0;
    s->pngcrush = getv(p_crush, MUIA_Selected) != 0;
    s->gif_quality = getv(p_gq, MUIA_Numeric_Value);
    s->gifsicle = getv(p_gifsicle, MUIA_Selected) != 0;
    s->svgcleaner = getv(p_svg, MUIA_Selected) != 0;
}

/* Save (archive) or Use. ENV: is written first: when that fails nothing
 * changes and the window stays open, so that nothing chosen is lost. Once
 * ENV: holds the new settings a new command line process reads them, so the
 * window takes them too (as Use), also when ENVARC: then fails; the user is
 * told that they were not kept for the next start. */
static void prefs_apply(int archive)
{
    io_settings t = q.set;
    char why[100];
    int r;
    prefs_read(&t);
    r = io_prefs_save(&t, archive);
    if (r != IO_PREFS_OK)
        Fault(IoErr(), NULL, (STRPTR)why, sizeof(why));
    if (r == IO_PREFS_ENV_FAILED) {
        MUI_Request(app, pwin, 0, "ImageOptim", tr(MSG_OK), tr(MSG_REQ_ENV), (IPTR)why);
        return;
    }
    q.set = t;                    /* the next run uses them; running files keep theirs */
    if (lossy_item)
        set(lossy_item, MUIA_Menuitem_Checked, q.set.lossy);
    set(pwin, MUIA_Window_Open, FALSE);
    if (r == IO_PREFS_ENVARC_FAILED)
        MUI_Request(app, win, 0, "ImageOptim", tr(MSG_OK), tr(MSG_REQ_ENVARC), (IPTR)why);
}

/* --- ARexx ---------------------------------------------------------------
 * After ImageOptim's AppleScript verbs (open, queue count), plus a job's state:
 *   ADD FILES/M/A      queue files or drawers; RESULT: number of files
 *   STATUS FILE/A      RESULT: state original-size size savings% tool|message
 *                      (state: waiting, running, optimized, optimal, failed, unknown)
 *   AGAIN FILE         one file, or every finished file
 *   QUEUECOUNT         RESULT: files waiting or running
 *   REVERT FILE/A      put the kept original back (Keep originals); RC 5 when
 *                      none was kept, 10 when it failed or the file is unknown
 *   QUIT
 * RC 0, or 10 for a file that is not in the queue. */

static char rexx_result[400];

static void rexx_set(const char *s)
{
    snprintf(rexx_result, sizeof(rexx_result), "%s", s);
    set(app, MUIA_Application_RexxString, (IPTR)rexx_result);
}

static io_job *find_job(const char *name)
{
    io_job *j;
    BPTR a, b;
    for (j = q.head; j; j = j->next)
        if (!strcmp(j->path, name))
            return j;
    if (!(a = Lock((STRPTR)name, SHARED_LOCK)))
        return NULL;
    for (j = q.head; j; j = j->next)
        if ((b = Lock((STRPTR)j->path, SHARED_LOCK))) {
            int same = SameLock(a, b) == LOCK_SAME;
            UnLock(b);
            if (same) break;
        }
    UnLock(a);
    return j;
}

AROS_UFH3S(IPTR, rx_add,
    AROS_UFHA(struct Hook *, h, A0), AROS_UFHA(Object *, o, A2), AROS_UFHA(IPTR *, args, A1))
{
    AROS_USERFUNC_INIT
    STRPTR *files = (STRPTR *)args[0];
    int n = 0;
    char buf[16];
    (void)h; (void)o;
    for (; files && *files; files++)
        n += io_queue_add_tree(&q, (char *)*files, added, NULL);
    io_queue_step(&q);
    update_summary();
    update_buttons();
    snprintf(buf, sizeof(buf), "%d", n);
    rexx_set(buf);
    return 0;
    AROS_USERFUNC_EXIT
}

AROS_UFH3S(IPTR, rx_status,
    AROS_UFHA(struct Hook *, h, A0), AROS_UFHA(Object *, o, A2), AROS_UFHA(IPTR *, args, A1))
{
    AROS_USERFUNC_INIT
    io_job *j = find_job((char *)args[0]);
    char buf[400], tools[80];
    static const char *names[] = { "waiting", "running", "optimized", "optimal", "failed" };
    (void)h; (void)o;
    if (!j) {
        rexx_set("unknown");
        return 10;
    }
    snprintf(buf, sizeof(buf), "%s %ld %ld %.1f %s", names[j->state], (long)j->size_original,
             (long)j->size_best,
             j->size_original > 0 ? 100.0 - 100.0 * j->size_best / j->size_original : 0.0,
             j->state == IO_FAILED ? j->message : io_job_besttool(j, tools, sizeof(tools)));
    rexx_set(buf);
    return 0;
    AROS_USERFUNC_EXIT
}

AROS_UFH3S(IPTR, rx_again,
    AROS_UFHA(struct Hook *, h, A0), AROS_UFHA(Object *, o, A2), AROS_UFHA(IPTR *, args, A1))
{
    AROS_USERFUNC_INIT
    (void)h; (void)o;
    if (args[0]) {
        io_job *j = find_job((char *)args[0]);
        if (!j) {
            rexx_set("unknown");
            return 10;
        }
        io_queue_again(j);
        io_queue_step(&q);
        update_buttons();
    } else
        again_all();
    rexx_set("");
    return 0;
    AROS_USERFUNC_EXIT
}

AROS_UFH3S(IPTR, rx_count,
    AROS_UFHA(struct Hook *, h, A0), AROS_UFHA(Object *, o, A2), AROS_UFHA(IPTR *, args, A1))
{
    AROS_USERFUNC_INIT
    io_job *j;
    int n = 0;
    char buf[16];
    (void)h; (void)o; (void)args;
    for (j = q.head; j; j = j->next)
        if (j->running || j->state == IO_WAITING)
            n++;
    snprintf(buf, sizeof(buf), "%d", n);
    rexx_set(buf);
    return 0;
    AROS_USERFUNC_EXIT
}

AROS_UFH3S(IPTR, rx_revert,
    AROS_UFHA(struct Hook *, h, A0), AROS_UFHA(Object *, o, A2), AROS_UFHA(IPTR *, args, A1))
{
    AROS_USERFUNC_INIT
    io_job *j = find_job((char *)args[0]);
    int r;
    (void)h; (void)o;
    if (!j) {
        rexx_set("unknown");
        return 10;
    }
    r = io_job_revert(j);
    update_summary();
    update_buttons();
    rexx_set(r > 0 ? "reverted" : r == 0 ? "nothing kept" : r == IO_SAVE_BUSY ? "busy" : j->message);
    return r > 0 ? 0 : r == 0 || r == IO_SAVE_BUSY ? 5 : 10;
    AROS_USERFUNC_EXIT
}

AROS_UFH3S(IPTR, rx_quit,
    AROS_UFHA(struct Hook *, h, A0), AROS_UFHA(Object *, o, A2), AROS_UFHA(IPTR *, args, A1))
{
    AROS_USERFUNC_INIT
    (void)h; (void)args;
    rexx_set("");
    DoMethod(o, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    return 0;
    AROS_USERFUNC_EXIT
}

AROS_UFH3S(IPTR, rx_show,
    AROS_UFHA(struct Hook *, h, A0), AROS_UFHA(Object *, o, A2), AROS_UFHA(IPTR *, args, A1))
{
    AROS_USERFUNC_INIT
    (void)h; (void)args;
    set(o, MUIA_Application_Iconified, FALSE);
    set(win, MUIA_Window_Open, TRUE);
    DoMethod(win, MUIM_Window_ToFront);
    set(win, MUIA_Window_Activate, TRUE);
    rexx_set("");
    return 0;
    AROS_USERFUNC_EXIT
}

static struct Hook h_add, h_status, h_again, h_count, h_revert, h_quit, h_show;
static struct MUI_Command commands[] = {
    { "ADD", "FILES/M/A", 1, &h_add, {0} },
    { "STATUS", "FILE/A", 1, &h_status, {0} },
    { "AGAIN", "FILE", 1, &h_again, {0} },
    { "QUEUECOUNT", NULL, 0, &h_count, {0} },
    { "REVERT", "FILE/A", 1, &h_revert, {0} },
    { "QUIT", NULL, 0, &h_quit, {0} },
    { "SHOW", NULL, 0, &h_show, {0} },
    { NULL, NULL, 0, NULL, {0} }
};

/* --- window ------------------------------------------------------------- */

static struct NewMenu menu[] = {
    { NM_TITLE, ML(MSG_MENU_PROJECT), 0, 0, 0, 0 },
    { NM_ITEM, ML(MSG_MENU_ADD), "O", 0, 0, (APTR)ID_ADD },
    { NM_ITEM, ML(MSG_MENU_AGAIN), "R", 0, 0, (APTR)ID_AGAIN },
    { NM_ITEM, ML(MSG_MENU_STOP), ".", 0, 0, (APTR)ID_STOP },
    { NM_ITEM, ML(MSG_MENU_SHOW), "D", 0, 0, (APTR)ID_SHOW },
    { NM_ITEM, ML(MSG_MENU_QUICKLOOK), "Y", 0, 0, (APTR)ID_QUICKLOOK },
    { NM_ITEM, NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM, ML(MSG_MENU_ABOUT), "?", 0, 0, (APTR)ID_ABOUT },
    { NM_ITEM, NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM, ML(MSG_MENU_QUIT), "Q", 0, 0, (APTR)MUIV_Application_ReturnID_Quit },
    { NM_TITLE, ML(MSG_MENU_EDIT), 0, 0, 0, 0 },
    { NM_ITEM, ML(MSG_MENU_COPY), "C", 0, 0, (APTR)ID_COPY },
    { NM_ITEM, ML(MSG_MENU_DATAURL), 0, 0, 0, (APTR)ID_DATAURL },
    { NM_ITEM, ML(MSG_MENU_PASTE), "V", 0, 0, (APTR)ID_PASTE },
    { NM_ITEM, ML(MSG_MENU_SELECTALL), "A", 0, 0, (APTR)ID_SELECTALL },
    { NM_ITEM, NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM, ML(MSG_MENU_REVERT), 0, 0, 0, (APTR)ID_REVERT },
    { NM_ITEM, ML(MSG_MENU_DELETE), 0, 0, 0, (APTR)ID_DELETE },
    { NM_ITEM, ML(MSG_MENU_DELETE_DONE), 0, 0, 0, (APTR)ID_DELETE_DONE },
    { NM_TITLE, ML(MSG_MENU_TOOLS), 0, 0, 0, 0 },
    { NM_ITEM, ML(MSG_MENU_LOSSY), 0, CHECKIT | MENUTOGGLE, 0, (APTR)ID_LOSSY },
    { NM_ITEM, ML(MSG_MENU_COLUMNS), 0, 0, 0, 0 },
    { NM_SUB, ML(MSG_COL_ORIGINAL), 0, CHECKIT | MENUTOGGLE, 0, (APTR)ID_COL_ORIGINAL },
    { NM_SUB, ML(MSG_COL_OPTIMIZED), 0, CHECKIT | MENUTOGGLE, 0, (APTR)ID_COL_SIZE },
    { NM_SUB, ML(MSG_COL_SAVED), 0, CHECKIT | MENUTOGGLE, 0, (APTR)ID_COL_SAVINGS },
    { NM_SUB, ML(MSG_COL_TOOL), 0, CHECKIT | MENUTOGGLE, 0, (APTR)ID_COL_TOOL },
    { NM_ITEM, NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM, ML(MSG_MENU_SETTINGS), "P", 0, 0, (APTR)ID_PREFS },
    { NM_END, NULL, 0, 0, 0, 0 }
};

static void add_wbargs(struct WBStartup *wb)
{
    LONG i;
    char p[1024];
    for (i = 1; wb && i < wb->sm_NumArgs && npending < MAXPENDING; i++)
        if (lockpath(wb->sm_ArgList[i].wa_Lock, (char *)wb->sm_ArgList[i].wa_Name, p, sizeof(p)) &&
            (pending[npending] = strdup(p)))
            npending++;
}

/* --- one window ---------------------------------------------------------
 * When ImageOptim already has its window open, a second start (files dropped
 * on its icon in a dock, a double-click, ImageOptim with names in a Shell)
 * hands the files to that window over its ARexx port and ends, as the Mac
 * version adds files dropped on its Dock icon to the open window. */

#define IO_REXXPORT "IMAGEOPTIM.1"

/* One command to the open window; 1 once it was answered without an error.
 * *result (when given) gets the number the command returned. */
static int rexx_send(struct MsgPort *reply, const char *cmd, long *result)
{
    struct RexxMsg *m;
    struct MsgPort *port;
    int sent = 0;
    if (!(m = CreateRexxMsg(reply, NULL, NULL)))
        return 0;
    m->rm_Action = RXCOMM;
    if (!(m->rm_Args[0] = (IPTR)CreateArgstring((STRPTR)cmd, strlen(cmd)))) {
        DeleteRexxMsg(m);
        return 0;
    }
    m->rm_Action |= RXFF_RESULT;
    Forbid();
    if ((port = FindPort((STRPTR)IO_REXXPORT))) {
        PutMsg(port, &m->rm_Node);
        sent = 1;
    }
    Permit();
    if (sent) {
        WaitPort(reply);
        GetMsg(reply);
        if (m->rm_Result1 != 0)
            sent = 0;
        else if (m->rm_Result2) {
            if (result)
                *result = atol((char *)m->rm_Result2);
            DeleteArgstring((UBYTE *)m->rm_Result2);
        }
    }
    DeleteArgstring((UBYTE *)m->rm_Args[0]);
    DeleteRexxMsg(m);
    return sent;
}

/* ADD "name", with the quote and star escaped for ReadArgs. 1 when the
 * window answered; *added is how many files it queued. */
static int rexx_add(struct MsgPort *reply, const char *name, long *added)
{
    size_t k = 0, len = strlen(name);
    char *cmd = malloc(2 * len + 8);
    int ok;
    if (!cmd)
        return 0;
    memcpy(cmd, "ADD \"", 5);
    k = 5;
    for (; *name; name++) {
        if (*name == '"' || *name == '*')
            cmd[k++] = '*';
        if (*name != '\n')
            cmd[k++] = *name;
    }
    cmd[k++] = '"';
    cmd[k] = 0;
    ok = rexx_send(reply, cmd, added);
    free(cmd);
    return ok;
}

/* Two starts at the same moment must not both find no window and both open
 * one: a start holds this semaphore from looking for the port until its own
 * port exists (or it gave up). Made by the first start; it stays for the
 * rest of the session, as other processes may hold a pointer to it. */
#define IO_STARTSEM "ImageOptim start"
static struct SignalSemaphore *start_sem;

static void start_lock(void)
{
    struct SignalSemaphore *s;
    Forbid();
    s = FindSemaphore((STRPTR)IO_STARTSEM);
    if (!s && (s = AllocMem(sizeof(*s) + sizeof(IO_STARTSEM), MEMF_PUBLIC | MEMF_CLEAR))) {
        s->ss_Link.ln_Name = (char *)(s + 1);
        strcpy(s->ss_Link.ln_Name, IO_STARTSEM);
        AddSemaphore(s);
    }
    Permit();
    if ((start_sem = s))
        ObtainSemaphore(s);
}

static void start_unlock(void)
{
    if (start_sem)
        ReleaseSemaphore(start_sem);
    start_sem = NULL;
}

/* Names that did not reach the open window, for one requester. */
static char unpassed_names[300];
static int nunpassed;

static void unpassed(const char *name)
{
    size_t k = strlen(unpassed_names);
    nunpassed++;
    if (k < sizeof(unpassed_names) - 8)
        snprintf(unpassed_names + k, sizeof(unpassed_names) - k, "%s%s", k ? ", " : "",
                 FilePart((STRPTR)name));
}

/* ADD one name; a name the window could not queue while no file of that
 * name exists counts as not passed (a file that is there but is no picture,
 * or is in the list already, is left out as in the window itself). */
static int pass_one(struct MsgPort *reply, const char *name)
{
    long added = -1;
    BPTR l;
    if (!rexx_add(reply, name, &added))
        return 0;
    if (added == 0) {
        if ((l = Lock((STRPTR)name, SHARED_LOCK)))
            UnLock(l);
        else
            unpassed(name);
    }
    return 1;
}

static void tell_unpassed(struct WBStartup *wb)
{
    struct EasyStruct es = { sizeof(struct EasyStruct), 0, (STRPTR)"ImageOptim", NULL, NULL };
    if (!nunpassed)
        return;
    if ((LocaleBase = (struct LocaleBase *)OpenLibrary((STRPTR)"locale.library", 38)))
        catalog = OpenCatalog(NULL, (STRPTR)"ImageOptim.catalog", OC_BuiltInLanguage, (IPTR)"english", TAG_DONE);
    es.es_TextFormat = (STRPTR)tr(MSG_REQ_NOTPASSED);
    es.es_GadgetFormat = (STRPTR)tr(MSG_OK);
    if (!wb)
        printf("ImageOptim: %d file(s) did not reach the open window: %s\n", nunpassed, unpassed_names);
    EasyRequest(NULL, &es, NULL, (IPTR)nunpassed, (IPTR)unpassed_names);
    locale_close();
}

/* 1 when an open ImageOptim took the files (or, without files, came to the
 * front); 0 to open a window here. Called with the start semaphore held. */
static int pass_to_open_window(char **files, int n, struct WBStartup *wb)
{
    struct MsgPort *reply;
    char p[1024], *a;
    int i, ok = 1;
    Forbid();
    i = FindPort((STRPTR)IO_REXXPORT) != NULL;
    Permit();
    if (!i)
        return 0;
    if (!(RexxSysBase = (struct RxsLib *)OpenLibrary((STRPTR)"rexxsyslib.library", 36)))
        return 0;
    if (!(reply = CreateMsgPort())) {
        CloseLibrary((struct Library *)RexxSysBase);
        return 0;
    }
    nunpassed = 0;
    unpassed_names[0] = 0;
    for (i = 0; ok && i < n; i++)
        if ((a = absolute(files[i]))) {
            ok = pass_one(reply, a);
            free(a);
        } else
            unpassed(files[i]);
    for (i = 1; ok && wb && i < wb->sm_NumArgs; i++)
        if (lockpath(wb->sm_ArgList[i].wa_Lock, (char *)wb->sm_ArgList[i].wa_Name, p, sizeof(p)))
            ok = pass_one(reply, p);
        else
            unpassed(wb->sm_ArgList[i].wa_Name ? (char *)wb->sm_ArgList[i].wa_Name : "?");
    if (ok)
        rexx_send(reply, "SHOW", NULL);
    DeleteMsgPort(reply);
    CloseLibrary((struct Library *)RexxSysBase);
    RexxSysBase = NULL;
    return ok;
}

/* A short timer for jobs waiting on the save lock of another ImageOptim:
 * the window keeps answering while that process saves. */
static struct MsgPort *tport;
static struct timerequest *treq;
static int tpending;

/* 1 when the timer is ready. Without it a job waiting for the lock would
 * not be tried again, so the window does not start without it. */
static int timer_open(void)
{
    if ((tport = CreateMsgPort()) &&
        (treq = (struct timerequest *)CreateIORequest(tport, sizeof(*treq))) &&
        OpenDevice((STRPTR)TIMERNAME, UNIT_VBLANK, (struct IORequest *)treq, 0) == 0)
        return 1;
    if (treq) DeleteIORequest((struct IORequest *)treq);
    if (tport) DeleteMsgPort(tport);
    treq = NULL;
    tport = NULL;
    return 0;
}

static void timer_start(void)
{
    if (!treq || tpending)
        return;
    treq->tr_node.io_Command = TR_ADDREQUEST;
    treq->tr_time.tv_secs = 0;
    treq->tr_time.tv_micro = 250000;
    SendIO((struct IORequest *)treq);
    tpending = 1;
}

static void timer_close(void)
{
    if (!treq)
        return;
    if (tpending) {
        AbortIO((struct IORequest *)treq);
        WaitIO((struct IORequest *)treq);
    }
    CloseDevice((struct IORequest *)treq);
    DeleteIORequest((struct IORequest *)treq);
    DeleteMsgPort(tport);
}

int io_gui_run(const io_settings *s, char **files, int n, struct WBStartup *wb,
               void (*log)(io_job *j, const char *tool, const char *args, void *data))
{
    /* Format and order from make_layout. The name takes the width the other
     * columns leave; a long name is shortened in the middle by zk_list
     * (column C_FILE of the texts), so its extension stays. */
    static struct zk_table_cfg tcfg = {
        NULL,
        columns, NULL, NULL, NULL, NULL,
        1, 1UL << C_FILE, NULL, 1, row_menu, row_chosen
    };
    struct TagItem dropback[] = { { MUIA_Background, MUII_TextBack }, { TAG_DONE, 0 } };
    Object *view, *add_b, *strip;
    ULONG sigs = 0;
    int i, running = 1, rc = RETURN_OK;

    /* Not with DEBUG: its log belongs to this start. */
    if (!log) {
        start_lock();
        if (pass_to_open_window(files, n, wb)) {
            start_unlock();
            tell_unpassed(wb);
            return nunpassed ? RETURN_WARN : RETURN_OK;
        }
    }
    if (!(pending = calloc(MAXPENDING, sizeof(char *)))) {
        start_unlock();
        return RETURN_FAIL;
    }
    if (io_queue_init(&q, s) < 0) {
        free(pending);
        start_unlock();
        return RETURN_FAIL;
    }
    q.changed = changed;
    q.log = log;
    q.nowait = 1;
    if (!timer_open()) {
        printf("ImageOptim: timer.device cannot be opened\n");
        io_queue_free(&q);
        free(pending);
        start_unlock();
        return RETURN_FAIL;
    }
    WorkbenchBase = OpenLibrary((STRPTR)"workbench.library", 44);
    if (!zk_table_init() || !zk_drop_init()) {
        printf("ImageOptim: NList.mcc or Zune classes are missing\n");
        io_queue_free(&q);
        free(pending);
        start_unlock();
        return RETURN_FAIL;
    }
    /* The user's language (Locale preferences), from PROGDIR:Catalogs or
     * LOCALE:Catalogs; English, built in, without a catalog. */
    if ((LocaleBase = (struct LocaleBase *)OpenLibrary((STRPTR)"locale.library", 38)))
        catalog = OpenCatalog(NULL, (STRPTR)"ImageOptim.catalog", OC_BuiltInLanguage, (IPTR)"english", TAG_DONE);
    set_menu_texts(menu);
    set_menu_texts(row_menu);
    drop_hook.h_Entry = (HOOKFUNC)drop_func;
    h_add.h_Entry = (HOOKFUNC)rx_add;
    h_status.h_Entry = (HOOKFUNC)rx_status;
    h_again.h_Entry = (HOOKFUNC)rx_again;
    h_count.h_Entry = (HOOKFUNC)rx_count;
    h_revert.h_Entry = (HOOKFUNC)rx_revert;
    h_quit.h_Entry = (HOOKFUNC)rx_quit;
    h_show.h_Entry = (HOOKFUNC)rx_show;

    make_layout(&q.set);
    tcfg.format = column_format;
    tcfg.order = column_order;
    view = zk_table_new(&tcfg, &table, NULL);
    menustrip = MUI_MakeObject(MUIO_MenustripNM, (IPTR)menu, 0);
    drop = zk_drop_new(tr(MSG_DROP), "PNG, JPEG, GIF, SVG", dropback);
    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"ImageOptim",
        MUIA_Application_Version, (IPTR)"$VER: ImageOptim " IO_VERSION " (" IO_DATE ")",
        MUIA_Application_Copyright, (IPTR)"ImageOptim by Kornel Lesinski and contributors; GPL v2 or later",
        MUIA_Application_Description, (IPTR)"Makes PNG, JPEG, GIF and SVG files smaller",
        MUIA_Application_Base, (IPTR)"IMAGEOPTIM",
        MUIA_Application_Commands, (IPTR)commands,
        MUIA_Application_Menustrip, (IPTR)menustrip,
        SubWindow, (IPTR)(win = WindowObject,
            MUIA_Window_Title, (IPTR)"ImageOptim",
            MUIA_Window_ID, MAKE_ID('I','O','M','W'),
            MUIA_Window_AppWindow, TRUE,
            WindowContents, (IPTR)VGroup,
                Child, (IPTR)(pages = PageGroup,
                    Child, (IPTR)drop,
                    Child, (IPTR)view,
                End),
                Child, (IPTR)(summary = TextObject,
                    MUIA_Text_Contents, (IPTR)"",
                    MUIA_Frame, MUIV_Frame_Text,
                End),
                Child, (IPTR)(strip = HGroup,
                    Child, (IPTR)(add_b = SimpleButton(tr(MSG_BTN_ADD))),
                    Child, (IPTR)(again_b = SimpleButton(tr(MSG_BTN_AGAIN))),
                    Child, (IPTR)(stop_b = SimpleButton(tr(MSG_BTN_STOP))),
                End),
            End,
        End),
        SubWindow, (IPTR)(pwin = prefs_window()),
    End;
    if (!app) {
        printf("ImageOptim: cannot create the window\n");
        timer_close();
        if (WorkbenchBase)
            CloseLibrary(WorkbenchBase);
        io_queue_free(&q);
        zk_table_exit();
        zk_drop_exit();
        locale_close();
        free(pending);
        start_unlock();
        return RETURN_FAIL;
    }
    /* The port IMAGEOPTIM.1 exists now: a later start hands its files here. */
    start_unlock();
    /* From the menustrip itself: Zune's Application MUIM_FindUData searches
     * the windows only, not the menustrip. */
    lossy_item = menustrip ? (Object *)DoMethod(menustrip, MUIM_FindUData, ID_LOSSY) : NULL;
    if (lossy_item)
        set(lossy_item, MUIA_Menuitem_Checked, q.set.lossy);
    check_column_items();

    prefs_notify();
    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (IPTR)app, 2,
             MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(win, MUIM_Notify, MUIA_AppMessage, MUIV_EveryTime, (IPTR)win, 3,
             MUIM_CallHook, (IPTR)&drop_hook, MUIV_TriggerValue);
    DoMethod(add_b, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2, MUIM_Application_ReturnID, ID_ADD);
    DoMethod(again_b, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2, MUIM_Application_ReturnID, ID_AGAIN);
    DoMethod(stop_b, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)app, 2, MUIM_Application_ReturnID, ID_STOP);
    DoMethod(table, MUIM_Notify, MUIA_NList_Active, MUIV_EveryTime, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_ACTIVE);
    DoMethod(table, MUIM_Notify, MUIA_NList_DoubleClick, MUIV_EveryTime, (IPTR)app, 2,
             MUIM_Application_ReturnID, ID_SHOW);
    set(win, MUIA_Window_Open, TRUE);
    update_summary();
    update_buttons();

    for (i = 0; i < n && npending < MAXPENDING; i++)
        if ((pending[npending] = absolute(files[i])))
            npending++;
        else
            lost(files[i]);
    add_wbargs(wb);
    if (npending || nlost)
        take_pending();

    while (running) {
        ULONG id = DoMethod(app, MUIM_Application_NewInput, (IPTR)&sigs);
        switch (id) {
        case MUIV_Application_ReturnID_Quit:
            if (io_queue_busy(&q) &&
                !MUI_Request(app, win, 0, "ImageOptim", tr(MSG_REQ_QUIT_BTN), "%s", (IPTR)tr(MSG_REQ_QUIT)))
                break;
            running = 0;
            break;
        case ID_DROP: take_pending(); break;
        case ID_ADD: add_files(); break;
        case ID_AGAIN: again_window(); break;
        case ID_STOP:
            io_queue_cancel(&q);
            update_buttons();
            /* The tools stop at their next check of Ctrl-C (src/aros/tool.c);
             * the originals stay untouched. */
            if (io_queue_busy(&q))
                set(summary, MUIA_Text_Contents,
                    (IPTR)tr(MSG_STOPPING));
            break;
        case ID_DELETE: delete_rows(0); break;
        case ID_DELETE_DONE: delete_rows(1); break;
        case ID_SHOW: show_drawers(); break;
        case ID_REVERT: revert_rows(); break;
        case ID_ACTIVE: update_summary(); break;
        case ID_COPY: copy_picture(); break;
        case ID_DATAURL: copy_dataurl(); break;
        case ID_PASTE: paste(); break;
        case ID_SELECTALL: select_all(); break;
        case ID_QUICKLOOK: quick_look(); break;
        case ID_COL_ORIGINAL:
        case ID_COL_SIZE:
        case ID_COL_SAVINGS:
        case ID_COL_TOOL: show_columns(); break;
        case ID_LOSSY: {
            /* As on the Mac, the menu item is the saved setting
             * (values.LossyEnabled): the next run uses it, the settings
             * checkbox follows and ENV:/ENVARC: keep it. Jobs already
             * running keep theirs. */
            IPTR v = 0;
            if (lossy_item && get(lossy_item, MUIA_Menuitem_Checked, &v)) {
                io_settings saved;
                q.set.lossy = v != 0;
                nnset(p_lossy, MUIA_Selected, q.set.lossy);
                set(p_jq, MUIA_Disabled, !q.set.lossy);
                set(p_pq, MUIA_Disabled, !q.set.lossy);
                set(p_gq, MUIA_Disabled, !q.set.lossy);
                io_settings_default(&saved);
                io_prefs_load(&saved);
                saved.lossy = q.set.lossy;
                io_prefs_save(&saved, 1);
            }
            break;
        }
        case ID_PREFS:
            if (!getv(pwin, MUIA_Window_Open))
                prefs_show(&q.set);
            set(pwin, MUIA_Window_Open, TRUE);
            break;
        case ID_PSAVE: prefs_apply(1); break;
        case ID_PUSE: prefs_apply(0); break;
        case ID_PCANCEL: set(pwin, MUIA_Window_Open, FALSE); break;
        case ID_PGUETZLI: prefs_guetzli_changed(); break;
        case ID_PJSTRIP: prefs_jstrip_off(); break;
        case ID_ABOUT:
            MUI_Request(app, win, 0, tr(MSG_ABOUT_TITLE), tr(MSG_OK),
                        "ImageOptim " IO_VERSION " for AROS\n\n%s\n\n"
                        "ImageOptim by Kornel Lesinski and contributors, GPL v2 or later.", (IPTR)tr(MSG_ABOUT));
            break;
        }
        if (running && sigs) {
            ULONG qmask = io_queue_signals(&q);
            ULONG tmask = tport ? 1UL << tport->mp_SigBit : 0;
            ULONG got;
            if (io_queue_retry(&q))
                timer_start();
            got = Wait(sigs | qmask | tmask | SIGBREAKF_CTRL_C);
            if (got & SIGBREAKF_CTRL_C)
                running = 0;
            if ((got & tmask) && tpending && GetMsg(tport)) {
                tpending = 0;
                qmask |= tmask;          /* step below */
                got |= 1UL << q.sig;
            }
            if (got & (1UL << q.sig)) {
                io_queue_step(&q);
                update_summary();
                update_buttons();
            }
            sigs = got & ~(qmask | tmask);
        }
    }
    /* Stop the tools and wait for them: the originals were not touched. */
    q.nowait = 0;
    if (io_queue_busy(&q)) {
        io_queue_cancel(&q);
        io_queue_step(&q);       /* jobs waiting for the save lock end here */
        while (io_queue_busy(&q)) {
            Wait(io_queue_signals(&q));
            io_queue_step(&q);
        }
    }
    set(win, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    timer_close();
    if (WorkbenchBase)
        CloseLibrary(WorkbenchBase);
    zk_table_exit();
    zk_drop_exit();
    locale_close();
    io_queue_free(&q);
    for (i = 0; i < npending; i++)
        free(pending[i]);
    free(pending);
    (void)strip;
    return rc;
}
