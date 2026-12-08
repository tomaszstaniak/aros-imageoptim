/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test aid: puts its arguments on clipboard unit 0 as FTXT, one line each
 * (the window's Paste takes them as file names).  clipput NAME [NAME ...] */
#include <string.h>
#include <stdio.h>
#include <proto/exec.h>
#include <proto/iffparse.h>
#include <libraries/iffparse.h>

#define ID_FTXT MAKE_ID('F','T','X','T')
#define ID_CHRS MAKE_ID('C','H','R','S')

struct Library *IFFParseBase;

int main(int argc, char **argv)
{
    char text[2048] = "";
    struct IFFHandle *iff;
    int i, ok = 0;
    LONG len;
    for (i = 1; i < argc; i++) {
        strncat(text, argv[i], sizeof(text) - strlen(text) - 2);
        if (i + 1 < argc)
            strcat(text, "\n");
    }
    len = (LONG)strlen(text);
    if (!(IFFParseBase = OpenLibrary((STRPTR)"iffparse.library", 39)))
        return 20;
    if ((iff = AllocIFF())) {
        if ((iff->iff_Stream = (IPTR)OpenClipboard(0))) {
            InitIFFasClip(iff);
            if (OpenIFF(iff, IFFF_WRITE) == 0) {
                ok = PushChunk(iff, ID_FTXT, ID_FORM, IFFSIZE_UNKNOWN) == 0 &&
                     PushChunk(iff, 0, ID_CHRS, len) == 0 && WriteChunkBytes(iff, text, len) == len &&
                     PopChunk(iff) == 0 && PopChunk(iff) == 0;
                CloseIFF(iff);
            }
            CloseClipboard((struct ClipboardHandle *)iff->iff_Stream);
        }
        FreeIFF(iff);
    }
    CloseLibrary(IFFParseBase);
    printf("clipput: %s\n", ok ? "ok" : "failed");
    return ok ? 0 : 10;
}
