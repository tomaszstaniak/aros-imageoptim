/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test aid: Paste's PNG writer (src/gui/clip.c) with a write error and a
 * failed rename forced. An existing file must stay byte for byte as it was
 * and no .iopaste/.ioold file may be left; without an error the file is
 * replaced by the PNG. A file someone else left as old.png.iopaste or
 * old.png.ioold stays byte for byte; when putting the original back fails,
 * it is kept and its name reported.   pastefail PICTURE DRAWER */
#include <stdio.h>
#include <string.h>
#define CLIP_TEST
#include "../../src/gui/clip.c"

static const char mine[] = "an existing file, must survive\n";
static int failures;

static void check(const char *what, int ok)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        failures++;
}

static int exists(const char *p)
{
    BPTR l = Lock((STRPTR)p, SHARED_LOCK);
    if (l)
        UnLock(l);
    return l != 0;
}

static const char theirs[] = "somebody else's file\n";

static int same_as(const char *p, const char *want)
{
    char buf[128];
    LONG n;
    BPTR fh = Open((STRPTR)p, MODE_OLDFILE);
    if (!fh)
        return 0;
    n = Read(fh, buf, sizeof(buf));
    Close(fh);
    return n == (LONG)strlen(want) && !memcmp(buf, want, n);
}

static int same(const char *p)
{
    return same_as(p, mine);
}

static int is_png(const char *p)
{
    UBYTE buf[8];
    BPTR fh = Open((STRPTR)p, MODE_OLDFILE);
    int ok;
    if (!fh)
        return 0;
    ok = Read(fh, buf, 8) == 8 && buf[0] == 0x89 && buf[1] == 'P';
    Close(fh);
    return ok;
}

static void put(const char *p, const char *text)
{
    BPTR fh = Open((STRPTR)p, MODE_NEWFILE);
    if (fh) {
        Write(fh, (APTR)text, strlen(text));
        Close(fh);
    }
}

static void put_mine(const char *p)
{
    put(p, mine);
}

static int clean(const char *dest)
{
    char t[600];
    snprintf(t, sizeof(t), "%s.iopaste", dest);
    if (exists(t))
        return 0;
    snprintf(t, sizeof(t), "%s.ioold", dest);
    return !exists(t);
}

int main(int argc, char **argv)
{
    char dest[512], fresh[700], fp[600], fo[600];
    int r;
    if (argc != 3) {
        printf("pastefail PICTURE DRAWER\n");
        return 10;
    }
    snprintf(dest, sizeof(dest), "%s", argv[2]);
    AddPart((STRPTR)dest, (STRPTR)"old.png", sizeof(dest));
    snprintf(fresh, sizeof(fresh), "%s", argv[2]);
    AddPart((STRPTR)fresh, (STRPTR)"new.png", sizeof(fresh));
    check("picture put on the clipboard", clip_put_picture_file(argv[1]) == CLIP_OK);

    put_mine(dest);
    clip_test_fail = 1;
    r = clip_get_picture_png(dest);
    check("write error reported", r == CLIP_E_WRITE && IoErr() == ERROR_DISK_FULL);
    check("write error: existing file unchanged", same(dest));
    check("write error: no temporary file left", clean(dest));

    clip_test_fail = 2;
    r = clip_get_picture_png(dest);
    check("rename error reported", r == CLIP_E_WRITE);
    check("rename error: existing file unchanged", same(dest));
    check("rename error: no temporary file left", clean(dest));

    clip_test_fail = 1;
    r = clip_get_picture_png(fresh);
    check("write error, new name: no file made", r == CLIP_E_WRITE && !exists(fresh) && clean(fresh));

    clip_test_fail = 0;
    r = clip_get_picture_png(dest);
    check("no error: existing file replaced by the PNG", r == CLIP_OK && is_png(dest) && clean(dest));
    r = clip_get_picture_png(fresh);
    check("no error: new file written", r == CLIP_OK && is_png(fresh) && clean(fresh));

    /* Somebody else's dest.iopaste and dest.ioold. */
    snprintf(fp, sizeof(fp), "%s.iopaste", dest);
    snprintf(fo, sizeof(fo), "%s.ioold", dest);
    put_mine(dest);
    put(fp, theirs);
    put(fo, theirs);
    r = clip_get_picture_png(dest);
    check("other .iopaste/.ioold: paste saved", r == CLIP_OK && is_png(dest));
    check("other .iopaste left byte for byte", same_as(fp, theirs));
    check("other .ioold left byte for byte", same_as(fo, theirs));
    snprintf(fresh, sizeof(fresh), "%s1", fp);
    check("other .iopaste/.ioold: no helper file left", !exists(fresh));
    snprintf(fresh, sizeof(fresh), "%s1", fo);
    check("other .iopaste/.ioold: no helper file left (old)", !exists(fresh));
    DeleteFile((STRPTR)fp);
    DeleteFile((STRPTR)fo);

    /* Moving the PNG in place and putting the original back both fail. */
    put_mine(dest);
    clip_test_fail = 3;
    r = clip_get_picture_png(dest);
    clip_test_fail = 0;
    check("put-back error reported as kept", r == CLIP_E_KEPT);
    check("put-back error: kept name given", !strcmp(clip_kept_name(), fo));
    check("put-back error: original kept byte for byte", same_as(clip_kept_name(), mine));
    check("put-back error: no .iopaste left", !exists(fp));
    DeleteFile((STRPTR)clip_kept_name());
    DeleteFile((STRPTR)dest);
    snprintf(fresh, sizeof(fresh), "%s", argv[2]);
    AddPart((STRPTR)fresh, (STRPTR)"new.png", sizeof(fresh));
    DeleteFile((STRPTR)fresh);

    printf("%s\n", failures ? "RESULT FAIL" : "RESULT PASS");
    return failures ? 10 : 0;
}
