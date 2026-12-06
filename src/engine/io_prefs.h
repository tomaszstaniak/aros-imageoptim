/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Saved settings, shared by the window and the command line.
 *
 * ENV:ImageOptim.prefs holds the settings in use, ENVARC:ImageOptim.prefs the
 * saved ones (copied to ENV: at boot, as every AROS preference). One line per
 * setting, "Name=value", with the names of ImageOptim's defaults.plist; lines
 * the program does not know are ignored, a value out of range is clamped, a
 * setting that is missing keeps its built-in value.
 *
 * Order in both front ends: built-in values (io_settings_default), then the
 * file (io_prefs_load), then the command line's arguments, which apply to that
 * call only. */
#ifndef IO_PREFS_H
#define IO_PREFS_H
#include "io_engine.h"

#define IO_PREFS_ENV    "ENV:ImageOptim.prefs"
#define IO_PREFS_ENVARC "ENVARC:ImageOptim.prefs"

/* Read ENV:ImageOptim.prefs over s (or the previous copy, name.old, that a
 * replacement cut short left). 1: read, 0: no file (s unchanged). */
int io_prefs_load(io_settings *s);

enum { IO_PREFS_OK, IO_PREFS_ENV_FAILED, IO_PREFS_ENVARC_FAILED };
/* Write the settings to ENV: ("Use"), and with archive then to ENVARC: too
 * ("Save"). IO_PREFS_ENV_FAILED: nothing changed. IO_PREFS_ENVARC_FAILED:
 * ENV: holds the new settings (they are in use for this session), ENVARC:
 * keeps its old file. The DOS error is in IoErr(). A file is replaced only
 * once its new copy is complete; the old one stays as name.old until then.
 * The tool drawer is not a preference and is not written. */
int io_prefs_save(const io_settings *s, int archive);
/* Clamp every value to the range the window offers. */
void io_prefs_clamp(io_settings *s);

#endif
