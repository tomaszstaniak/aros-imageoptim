/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef IO_GUI_H
#define IO_GUI_H
#include <workbench/startup.h>
#include "../engine/io_engine.h"
/* The window on the engine's queue, with the ARexx port IMAGEOPTIM.n.
 * files (n names, may be 0) and the Workbench arguments (may be NULL) are
 * queued at once. log, when not NULL, gets each tool's argument line as it
 * starts (the command line's DEBUG). Returns a DOS return code. */
int io_gui_run(const io_settings *s, char **files, int n, struct WBStartup *wb,
               void (*log)(io_job *j, const char *tool, const char *args, void *data));
#endif
