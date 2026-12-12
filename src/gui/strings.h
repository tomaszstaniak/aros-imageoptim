/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Every text of the window, for the catalogs (locale.library).
 *
 *   S(ID, "English", "ImageOptim's English text or empty")
 *
 * The third field names the text of ImageOptim for macOS (Base.lproj xib or
 * Localizable.strings) whose translations scripts/make-catalogs.py takes for
 * this one; texts ImageOptim does not have get their translations from
 * locale/<language>.txt. The catalog ID is the position in this list: add new
 * texts at the end only. A "_" marks the key letter of a button; printf
 * formats must stay the same in every translation. The Shell command and the
 * ARexx port stay in English. */
#ifndef IO_STRINGS_H
#define IO_STRINGS_H

#define IO_STRINGS \
    S(MSG_COL_STATUS, "Status", "") \
    S(MSG_COL_SIZE, "Size", "Size") \
    S(MSG_COL_SAVED, "Saved", "Savings") \
    S(MSG_COL_FILE, "File", "File") \
    S(MSG_ST_WAITING, "Waiting", "") \
    S(MSG_ST_WORKING, "Working", "") \
    S(MSG_ST_STOPPING, "Stopping", "") \
    S(MSG_ST_OPTIMIZED, "Optimized", "") \
    S(MSG_ST_OPTIMAL, "Optimal", "") \
    S(MSG_ST_ERROR, "Error", "") \
    S(MSG_ST_STOPPED, "Stopped", "") \
    S(MSG_SUM_FILES, "Files: %d", "") \
    S(MSG_SUM_SAVED, "Files: %d, saved %s (%.1f%%)", "") \
    S(MSG_SUM_BUSY, ", optimizing", "") \
    S(MSG_BTN_ADD, "_Add...", "Add Files…") \
    S(MSG_BTN_AGAIN, "A_gain", "Again") \
    S(MSG_BTN_STOP, "_Stop", "Stop") \
    S(MSG_DROP, "Drop files or drawers here", "") \
    S(MSG_MENU_PROJECT, "Project", "") \
    S(MSG_MENU_ADD, "Add files...", "Add Files…") \
    S(MSG_MENU_AGAIN, "Optimize again", "") \
    S(MSG_MENU_STOP, "Stop", "Stop") \
    S(MSG_MENU_SHOW, "Open drawer", "") \
    S(MSG_MENU_ABOUT, "About...", "About ImageOptim") \
    S(MSG_MENU_QUIT, "Quit", "Quit ImageOptim") \
    S(MSG_MENU_EDIT, "Edit", "Edit") \
    S(MSG_MENU_REVERT, "Revert to original", "") \
    S(MSG_MENU_DELETE, "Delete", "Delete") \
    S(MSG_MENU_DELETE_DONE, "Delete completed", "Delete Completed") \
    S(MSG_MENU_TOOLS, "Tools", "Tools") \
    S(MSG_MENU_LOSSY, "Lossy minification", "Lossy minification") \
    S(MSG_MENU_SETTINGS, "Settings...", "Preferences…") \
    S(MSG_ROW_MENU, "File", "File") \
    S(MSG_PREFS_TITLE, "ImageOptim Settings", "ImageOptim Preferences") \
    S(MSG_TAB_GENERAL, "General", "General") \
    S(MSG_P_LOSSY, "Enable lossy minification", "Enable lossy minification") \
    S(MSG_P_LOSSY_HINT, "Makes files much smaller, but may change how images look.", \
      "Makes files much smaller, but may change how images look") \
    S(MSG_P_LEVEL, "Optimization level", "Optimization level") \
    S(MSG_P_FAST, "Fast", "Fast") \
    S(MSG_P_INSANE, "Insane", "Insane") \
    S(MSG_P_JOBS, "Files at once", "") \
    S(MSG_P_DATES, "Keep each file's date", "") \
    S(MSG_P_KEEPORIG, "Keep originals as name.bak", "") \
    S(MSG_P_KEEPORIG_HINT, "Revert to original puts a kept original back.", "") \
    S(MSG_P_MAXQ, "Maximum quality", "") \
    S(MSG_P_MINQ, "Minimum quality", "") \
    S(MSG_P_QUALITY, "Quality", "Quality") \
    S(MSG_P_LOSSY_ONLY, "Used with lossy minification.", "") \
    S(MSG_P_STRIP_JPEG, "Strip JPEG metadata (EXIF, colour profiles, GPS, rotation)", \
      "Strip JPEG metadata (EXIF, color profiles, GPS, rotation, etc.)") \
    S(MSG_P_GUETZLI, "Guetzli (very slow)", "") \
    S(MSG_P_GUETZLI_HINT, "Runs on a file's first optimization at a quality of 80 or more, also without\nlossy minification. Switching it on sets the quality to 85 and strips metadata.", "") \
    S(MSG_P_STRIP_PNG, "Strip PNG metadata (gamma, colour profiles, optional chunks)", \
      "Strip PNG metadata (gamma, color profiles, optional chunks)") \
    S(MSG_P_SAVE, "_Save", "") \
    S(MSG_P_USE, "_Use", "") \
    S(MSG_P_CANCEL, "_Cancel", "") \
    S(MSG_OK, "_OK", "") \
    S(MSG_REQ_DROPLOST, "%ld dropped name(s) could not be read in full.", "") \
    S(MSG_REQ_LOST, "%ld file(s) were not added: their full path could not be found.\n%s", "") \
    S(MSG_REQ_NOTPASSED, "%ld file(s) could not be handed to the open ImageOptim window.\n%s", "") \
    S(MSG_ASL_TITLE, "Add files to optimize", "") \
    S(MSG_REQ_NODRAWER, "The Workbench program did not open the drawer.", "") \
    S(MSG_REQ_NOWBLIB, "workbench.library could not be opened.", "") \
    S(MSG_REQ_REVERT_BUSY, "Another ImageOptim is saving files. Try again in a moment.", "") \
    S(MSG_REQ_NOTKEPT, "No original was kept for this file.\nSwitch on Keep originals in Settings before optimizing.", "") \
    S(MSG_REQ_ENV, "The settings could not be written to ENV:, nothing was changed.\n%s", "") \
    S(MSG_REQ_ENVARC, "The settings are in use until AROS is restarted, but they could not be\nsaved to ENVARC: for later starts.\n%s", "") \
    S(MSG_REQ_QUIT_BTN, "_Stop and quit|_Cancel", "") \
    S(MSG_REQ_QUIT, "Files are still being optimized.\nTheir originals stay as they are.", "") \
    S(MSG_STOPPING, "Stopping: the files being worked on finish their current tool first; their originals stay as they are.", "") \
    S(MSG_ABOUT_TITLE, "About ImageOptim", "About ImageOptim") \
    S(MSG_ABOUT, "Makes PNG, JPEG, GIF and SVG files smaller with\nzopflipng, OxiPNG, AdvPNG, pngquant, MozJPEG, jpegoptim,\nGuetzli, Gifsicle and svgcleaner.", "") \
    S(MSG_E_NOGAIN, "File cannot be optimized any further", "File cannot be optimized any further") \
    S(MSG_E_OPEN, "Can't open the file", "Can't open the file") \
    S(MSG_E_TYPE, "File is neither PNG, GIF nor JPEG", "File is neither PNG, GIF nor JPEG") \
    S(MSG_E_OPTIMIZED, "Optimized successfully with %s", "Optimized successfully with %@") \
    S(MSG_E_REVERTED, "Reverted to original", "Reverted to original") \
    S(MSG_E_STOPPED, "Stopped", "") \
    S(MSG_COL_ORIGINAL, "Original size", "Original Size") \
    S(MSG_COL_OPTIMIZED, "Optimized size", "Optimized Size") \
    S(MSG_COL_TOOL, "Best tool", "Best tool") \
    S(MSG_MENU_COLUMNS, "Show columns", "Show Columns") \
    S(MSG_MENU_COPY, "Copy", "Copy") \
    S(MSG_MENU_DATAURL, "Copy as Data URL", "Copy as Data URL") \
    S(MSG_MENU_PASTE, "Paste", "Paste") \
    S(MSG_MENU_SELECTALL, "Select all", "Select All") \
    S(MSG_MENU_QUICKLOOK, "Quick Look", "Quick Look") \
    S(MSG_P_LOWPRI, "Run the compressors at low priority", "") \
    S(MSG_P_LOWPRI_HINT, "Other programs stay quick; optimizing waits while they are busy.", "") \
    S(MSG_ASL_PASTE, "Save the pasted picture as PNG", "") \
    S(MSG_REQ_EXISTS, "%s already exists.", "") \
    S(MSG_REQ_REPLACE_BTN, "_Replace|_Cancel", "") \
    S(MSG_REQ_CLIP, "The clipboard could not be used.", "") \
    S(MSG_REQ_NODT, "No datatype can read this picture.", "") \
    S(MSG_REQ_MEM, "There is not enough memory for this picture.", "") \
    S(MSG_REQ_WRITE, "The picture could not be saved.\n%s", "") \
    S(MSG_REQ_KEPT, "The picture could not be saved (%s),\nand the original file could not be put back.\nIt is kept as %s", "") \
    S(MSG_REQ_PASTE_EMPTY, "The clipboard holds no picture and no file names.", "") \
    S(MSG_REQ_DATAURL, "Copy as Data URL takes finished files of up to 100 KB.", "") \
    S(MSG_REQ_NOVIEWER, "MultiView could not be started.", "") \
    S(MSG_REQ_GUETZLI_SLOW, "Guetzli is very slow.\nIt can take up to 30 minutes per image, and AROS may react slowly while Guetzli is running.", "")

enum io_msg {
#define S(id, en, up) id,
    IO_STRINGS
#undef S
    MSG_COUNT
};

/* The text of id in the user's language: the catalog's, or the English one. */
const char *tr(enum io_msg id);

#endif
