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
#include <devices/timer.h>
#include <aros/asmcall.h>
#include <aros/macros.h>
#include "zk_table.h"
#include "zk_drop.h"
#include "zk_text_aros.h"
#include "gui.h"
#include "../engine/io_prefs.h"
#include "../version.h"

enum {
    ID_DROP = 1, ID_ADD, ID_AGAIN, ID_STOP, ID_DELETE, ID_DELETE_DONE, ID_ABOUT, ID_LOSSY,
    ID_ACTIVE, ID_SHOW, ID_PREFS, ID_PSAVE, ID_PUSE, ID_PCANCEL
};

struct Library *WorkbenchBase;

static io_queue q;
static Object *app, *win, *table, *pages, *summary, *again_b, *stop_b, *lossy_item, *drop;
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
    case IO_WAITING: return "Waiting";
    case IO_RUNNING: return j->cancelled ? "Stopping" : "Working";
    case IO_OPTIMIZED: return "Optimized";
    case IO_NOGAIN: return "Optimal";
    default: return j->cancelled || !strcmp(j->message, "Stopped") ? "Stopped" : "Error";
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

static void columns(void *ctx, APTR entry, char **col)
{
    static char name[512], size[32], saving[32], state[32];
    io_job *j = entry;
    (void)ctx;
    /* Format order: Status, Size, Saved, File (File last, so NList gives it
     * the width the others leave); shown File first (COLUMN_ORDER). */
    if (!j) {
        col[0] = "Status";
        col[1] = "Size";
        col[2] = "Saved";
        col[3] = "File";
        return;
    }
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
    col[0] = state;
    col[1] = size;
    col[2] = saving;
    col[3] = name;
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
        if ((j->state == IO_OPTIMIZED || j->state == IO_NOGAIN) && j->size_original > 0) {
            human(j->size_original, a, sizeof(a));
            human(j->size_best, b, sizeof(b));
            io_job_besttool(j, tools, sizeof(tools));
            snprintf(text, sizeof(text), "%s -> %s (-%.1f%%)%s%s", a, b,
                     100.0 - 100.0 * j->size_best / j->size_original, tools[0] ? ", " : "", tools);
        } else
            snprintf(text, sizeof(text), "%s", j->message);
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
        snprintf(text, sizeof(text), "%d file%s%s", files, files == 1 ? "" : "s",
                 busy ? ", optimizing" : "");
    else {
        char a[32];
        human((LONG)(orig - now), a, sizeof(a));
        snprintf(text, sizeof(text), "%d file%s, saved %s (%.1f%%)%s", files, files == 1 ? "" : "s", a,
                 100.0 * (orig - now) / orig, busy ? ", optimizing" : "");
    }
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
        MUI_Request(app, win, 0, "ImageOptim", "_OK", "%ld dropped name(s) could not be read in full.",
                    (long)ndroplost);
        ndroplost = 0;
    }
    if (nlost) {
        /* the names as DOS gave them: the requester draws the system's set */
        MUI_Request(app, win, 0, "ImageOptim", "_OK",
                    "%ld file(s) were not added: their full path could not be found.\n%s", (long)nlost,
                    (IPTR)lost_names);
        nlost = 0;
        lost_names[0] = 0;
    }
}

static void add_files(void)
{
    struct FileRequester *fr = MUI_AllocAslRequestTags(ASL_FileRequest,
                                                       ASLFR_TitleText, (IPTR)"Add files to optimize",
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
        MUI_Request(app, win, 0, "ImageOptim", "_OK",
                    WorkbenchBase ? "The Workbench program did not open the drawer."
                                  : "workbench.library could not be opened.");
}

static struct NewMenu row_menu[] = {
    { NM_TITLE, "File", 0, 0, 0, 0 },
    { NM_ITEM, "Open drawer", 0, 0, 0, (APTR)ID_SHOW },
    { NM_ITEM, "Optimize again", 0, 0, 0, (APTR)ID_AGAIN },
    { NM_ITEM, NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM, "Delete", 0, 0, 0, (APTR)ID_DELETE },
    { NM_END, NULL, 0, 0, 0, 0 }
};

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

static Object *pwin, *p_save, *p_use, *p_cancel, *p_lossy, *p_level, *p_jobs, *p_dates, *p_jq, *p_jstrip, *p_jopt, *p_jtran, *p_guetzli,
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

static const char *ptitles[] = { "General", "JPEG", "PNG", "GIF", "SVG", NULL };

static Object *prefs_window(void)
{
    return WindowObject,
        MUIA_Window_Title, (IPTR)"ImageOptim Settings",
        MUIA_Window_ID, MAKE_ID('I','O','P','R'),
        WindowContents, (IPTR)VGroup,
            Child, (IPTR)RegisterGroup(ptitles),
                MUIA_Register_Frame, TRUE,
                Child, (IPTR)VGroup,
                    Child, (IPTR)checkline(&p_lossy, "Enable lossy minification"),
                    Child, (IPTR)hint("Makes files much smaller, but may change how images look."),
                    Child, (IPTR)ColGroup(2),
                        Child, (IPTR)Label1("Optimization level"),
                        Child, (IPTR)HGroup,
                            Child, (IPTR)Label1("Fast"),
                            Child, (IPTR)slider(&p_level, 0, 6),
                            Child, (IPTR)Label1("Insane"),
                        End,
                        Child, (IPTR)Label1("Files at once"),
                        Child, (IPTR)slider(&p_jobs, 1, 8),
                    End,
                    Child, (IPTR)checkline(&p_dates, "Keep each file's date"),
                    Child, (IPTR)VSpace(0),
                End,
                Child, (IPTR)VGroup,
                    Child, (IPTR)ColGroup(2),
                        Child, (IPTR)Label1("Maximum quality"),
                        Child, (IPTR)slider(&p_jq, 50, 99),
                    End,
                    Child, (IPTR)hint("Used with lossy minification."),
                    Child, (IPTR)checkline(&p_jstrip, "Strip JPEG metadata (EXIF, colour profiles, GPS, rotation)"),
                    Child, (IPTR)checkline(&p_jopt, "JPEGOptim"),
                    Child, (IPTR)checkline(&p_jtran, "Jpegtran"),
                    Child, (IPTR)checkline(&p_guetzli, "Guetzli (very slow)"),
                    Child, (IPTR)hint("Guetzli runs only with lossy minification and a quality of 80 or more."),
                    Child, (IPTR)VSpace(0),
                End,
                Child, (IPTR)VGroup,
                    Child, (IPTR)ColGroup(2),
                        Child, (IPTR)Label1("Minimum quality"),
                        Child, (IPTR)slider(&p_pq, 40, 100),
                    End,
                    Child, (IPTR)hint("Used with lossy minification."),
                    Child, (IPTR)checkline(&p_pstrip, "Strip PNG metadata (gamma, colour profiles, optional chunks)"),
                    Child, (IPTR)checkline(&p_zopfli, "Zopfli"),
                    Child, (IPTR)checkline(&p_oxi, "OxiPNG"),
                    Child, (IPTR)checkline(&p_adv, "AdvPNG"),
                    Child, (IPTR)checkline(&p_crush, "PNGCrush"),
                    Child, (IPTR)VSpace(0),
                End,
                Child, (IPTR)VGroup,
                    Child, (IPTR)ColGroup(2),
                        Child, (IPTR)Label1("Quality"),
                        Child, (IPTR)slider(&p_gq, 40, 100),
                    End,
                    Child, (IPTR)hint("Used with lossy minification."),
                    Child, (IPTR)checkline(&p_gifsicle, "Gifsicle"),
                    Child, (IPTR)VSpace(0),
                End,
                Child, (IPTR)VGroup,
                    Child, (IPTR)checkline(&p_svg, "svgcleaner"),
                    Child, (IPTR)VSpace(0),
                End,
            End,
            Child, (IPTR)HGroup,
                Child, (IPTR)(p_save = SimpleButton("_Save")),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(p_use = SimpleButton("_Use")),
                Child, (IPTR)HSpace(0),
                Child, (IPTR)(p_cancel = SimpleButton("_Cancel")),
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
    /* The qualities apply to lossy minification only (as in the original). */
    DoMethod(p_lossy, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)p_jq, 3, MUIM_Set, MUIA_Disabled,
             MUIV_NotTriggerValue);
    DoMethod(p_lossy, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)p_pq, 3, MUIM_Set, MUIA_Disabled,
             MUIV_NotTriggerValue);
    DoMethod(p_lossy, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (IPTR)p_gq, 3, MUIM_Set, MUIA_Disabled,
             MUIV_NotTriggerValue);
}

static void prefs_show(const io_settings *s)
{
    set(p_lossy, MUIA_Selected, s->lossy);
    set(p_jq, MUIA_Disabled, !s->lossy);
    set(p_pq, MUIA_Disabled, !s->lossy);
    set(p_gq, MUIA_Disabled, !s->lossy);
    set(p_level, MUIA_Numeric_Value, s->level);
    set(p_jobs, MUIA_Numeric_Value, s->jobs);
    set(p_dates, MUIA_Selected, s->preserve_dates);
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

static int getv(Object *o, ULONG attr)
{
    IPTR v = 0;
    get(o, attr, &v);
    return (int)v;
}

static void prefs_read(io_settings *s)
{
    s->lossy = getv(p_lossy, MUIA_Selected) != 0;
    s->level = getv(p_level, MUIA_Numeric_Value);
    s->jobs = getv(p_jobs, MUIA_Numeric_Value);
    s->preserve_dates = getv(p_dates, MUIA_Selected) != 0;
    s->jpeg_max_quality = getv(p_jq, MUIA_Numeric_Value);
    s->strip_jpeg = getv(p_jstrip, MUIA_Selected) != 0;
    s->jpegoptim = getv(p_jopt, MUIA_Selected) != 0;
    s->jpegtran = getv(p_jtran, MUIA_Selected) != 0;
    s->guetzli = getv(p_guetzli, MUIA_Selected) != 0;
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
        MUI_Request(app, pwin, 0, "ImageOptim", "_OK",
                    "The settings could not be written to ENV:, nothing was changed.\n%s", (IPTR)why);
        return;
    }
    q.set = t;                    /* the next run uses them; running files keep theirs */
    if (lossy_item)
        set(lossy_item, MUIA_Menuitem_Checked, q.set.lossy);
    set(pwin, MUIA_Window_Open, FALSE);
    if (r == IO_PREFS_ENVARC_FAILED)
        MUI_Request(app, win, 0, "ImageOptim", "_OK",
                    "The settings are in use until AROS is restarted, but they could not be\n"
                    "saved to ENVARC: for later starts.\n%s", (IPTR)why);
}

/* --- ARexx ---------------------------------------------------------------
 * After ImageOptim's AppleScript verbs (open, queue count), plus a job's state:
 *   ADD FILES/M/A      queue files or drawers; RESULT: number of files
 *   STATUS FILE/A      RESULT: state original-size size savings% tool|message
 *                      (state: waiting, running, optimized, optimal, failed, unknown)
 *   AGAIN FILE         one file, or every finished file
 *   QUEUECOUNT         RESULT: files waiting or running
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

static struct Hook h_add, h_status, h_again, h_count, h_quit;
static struct MUI_Command commands[] = {
    { "ADD", "FILES/M/A", 1, &h_add, {0} },
    { "STATUS", "FILE/A", 1, &h_status, {0} },
    { "AGAIN", "FILE", 1, &h_again, {0} },
    { "QUEUECOUNT", NULL, 0, &h_count, {0} },
    { "QUIT", NULL, 0, &h_quit, {0} },
    { NULL, NULL, 0, NULL, {0} }
};

/* --- window ------------------------------------------------------------- */

static struct NewMenu menu[] = {
    { NM_TITLE, "Project", 0, 0, 0, 0 },
    { NM_ITEM, "Add files...", "O", 0, 0, (APTR)ID_ADD },
    { NM_ITEM, "Optimize again", "R", 0, 0, (APTR)ID_AGAIN },
    { NM_ITEM, "Stop", ".", 0, 0, (APTR)ID_STOP },
    { NM_ITEM, "Open drawer", "D", 0, 0, (APTR)ID_SHOW },
    { NM_ITEM, NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM, "About...", "?", 0, 0, (APTR)ID_ABOUT },
    { NM_ITEM, NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM, "Quit", "Q", 0, 0, (APTR)MUIV_Application_ReturnID_Quit },
    { NM_TITLE, "Edit", 0, 0, 0, 0 },
    { NM_ITEM, "Delete", 0, 0, 0, (APTR)ID_DELETE },
    { NM_ITEM, "Delete completed", 0, 0, 0, (APTR)ID_DELETE_DONE },
    { NM_TITLE, "Tools", 0, 0, 0, 0 },
    { NM_ITEM, "Lossy minification", 0, CHECKIT | MENUTOGGLE, 0, (APTR)ID_LOSSY },
    { NM_ITEM, NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM, "Settings...", "P", 0, 0, (APTR)ID_PREFS },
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
    /* Format order Status, Size, Saved, File; shown File, Status, Size,
     * Saved. NList gives the last column of the format the width the others
     * leave (its default weight), so the name takes what is left without a
     * width option: only BAR and P= are used, because NList's format parser
     * on 64-bit AROS stores the other options in the wrong fields (struct
     * parse_format in NList_func3.c has LONG switches where ReadArgs writes
     * IPTR) and PARTCOLSUBST writes past the structure. A long name is
     * shortened in the middle by zk_list, so its extension stays. */
    static const signed char order[] = { 3, 0, 1, 2, -1 };
    static struct zk_table_cfg tcfg = {
        "BAR,BAR P=\33r,P=\33r,BAR",
        columns, NULL, NULL, NULL, NULL,
        1, 1UL << 3, order, 1, row_menu, row_chosen
    };
    struct TagItem dropback[] = { { MUIA_Background, MUII_TextBack }, { TAG_DONE, 0 } };
    Object *view, *add_b, *strip, *menustrip;
    ULONG sigs = 0;
    int i, running = 1, rc = RETURN_OK;

    if (!(pending = calloc(MAXPENDING, sizeof(char *))))
        return RETURN_FAIL;
    if (io_queue_init(&q, s) < 0) {
        free(pending);
        return RETURN_FAIL;
    }
    q.changed = changed;
    q.log = log;
    q.nowait = 1;
    if (!timer_open()) {
        printf("ImageOptim: timer.device cannot be opened\n");
        io_queue_free(&q);
        free(pending);
        return RETURN_FAIL;
    }
    WorkbenchBase = OpenLibrary((STRPTR)"workbench.library", 44);
    if (!zk_table_init() || !zk_drop_init()) {
        printf("ImageOptim: NList.mcc or Zune classes are missing\n");
        io_queue_free(&q);
        free(pending);
        return RETURN_FAIL;
    }
    drop_hook.h_Entry = (HOOKFUNC)drop_func;
    h_add.h_Entry = (HOOKFUNC)rx_add;
    h_status.h_Entry = (HOOKFUNC)rx_status;
    h_again.h_Entry = (HOOKFUNC)rx_again;
    h_count.h_Entry = (HOOKFUNC)rx_count;
    h_quit.h_Entry = (HOOKFUNC)rx_quit;

    view = zk_table_new(&tcfg, &table, NULL);
    menustrip = MUI_MakeObject(MUIO_MenustripNM, (IPTR)menu, 0);
    drop = zk_drop_new("Drop files or drawers here", "PNG, JPEG, GIF, SVG", dropback);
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
                    Child, (IPTR)(add_b = SimpleButton("_Add...")),
                    Child, (IPTR)(again_b = SimpleButton("A_gain")),
                    Child, (IPTR)(stop_b = SimpleButton("_Stop")),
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
        free(pending);
        return RETURN_FAIL;
    }
    /* From the menustrip itself: Zune's Application MUIM_FindUData searches
     * the windows only, not the menustrip. */
    lossy_item = menustrip ? (Object *)DoMethod(menustrip, MUIM_FindUData, ID_LOSSY) : NULL;
    if (lossy_item)
        set(lossy_item, MUIA_Menuitem_Checked, q.set.lossy);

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
                !MUI_Request(app, win, 0, "ImageOptim", "_Stop and quit|_Cancel",
                             "Files are still being optimized.\nTheir originals stay as they are."))
                break;
            running = 0;
            break;
        case ID_DROP: take_pending(); break;
        case ID_ADD: add_files(); break;
        case ID_AGAIN: again_window(); break;
        case ID_STOP:
            io_queue_cancel(&q);
            update_buttons();
            /* A tool that is computing does not see Ctrl-C: the job ends when
             * the tool does, with the original untouched. */
            if (io_queue_busy(&q))
                set(summary, MUIA_Text_Contents,
                    (IPTR)"Stopping: the files being worked on finish their current tool first; their originals stay as they are.");
            break;
        case ID_DELETE: delete_rows(0); break;
        case ID_DELETE_DONE: delete_rows(1); break;
        case ID_SHOW: show_drawers(); break;
        case ID_ACTIVE: update_summary(); break;
        case ID_LOSSY: {
            /* For the next run, in this window only (Settings saves it); the
             * settings checkbox follows. Jobs already running keep theirs. */
            IPTR v = 0;
            if (lossy_item && get(lossy_item, MUIA_Menuitem_Checked, &v)) {
                q.set.lossy = v != 0;
                nnset(p_lossy, MUIA_Selected, q.set.lossy);
                set(p_jq, MUIA_Disabled, !q.set.lossy);
                set(p_pq, MUIA_Disabled, !q.set.lossy);
                set(p_gq, MUIA_Disabled, !q.set.lossy);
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
        case ID_ABOUT:
            MUI_Request(app, win, 0, "About ImageOptim", "_OK",
                        "ImageOptim " IO_VERSION " for AROS\n\n"
                        "Makes PNG, JPEG, GIF and SVG files smaller with\n"
                        "zopflipng, OxiPNG, AdvPNG, pngquant, MozJPEG, jpegoptim,\n"
                        "Guetzli, Gifsicle and svgcleaner.\n\n"
                        "ImageOptim by Kornel Lesinski and contributors, GPL v2 or later.");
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
    io_queue_free(&q);
    for (i = 0; i < npending; i++)
        free(pending[i]);
    free(pending);
    (void)strip;
    return rc;
}
