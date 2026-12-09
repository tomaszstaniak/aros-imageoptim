/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test aid: writes a file's bytes to clipboard unit 0 as they are, for
 * example a clip another program wrote earlier (an IFF FORM).
 *   clipfile FILE */
#include <stdio.h>
#include <stdlib.h>
#include <exec/io.h>
#include <devices/clipboard.h>
#include <proto/exec.h>
#include <proto/dos.h>

int main(int argc, char **argv)
{
    struct MsgPort *port;
    struct IOClipReq *io;
    BPTR fh;
    LONG len;
    UBYTE *buf;
    int rc = 20;
    if (argc != 2 || !(fh = Open((STRPTR)argv[1], MODE_OLDFILE))) {
        printf("clipfile FILE\n");
        return 10;
    }
    Seek(fh, 0, OFFSET_END);
    len = Seek(fh, 0, OFFSET_BEGINNING);
    buf = len > 0 ? malloc(len) : NULL;
    if (!buf || Read(fh, buf, len) != len) {
        Close(fh);
        printf("clipfile: cannot read %s\n", argv[1]);
        return 20;
    }
    Close(fh);
    if ((port = CreateMsgPort())) {
        if ((io = (struct IOClipReq *)CreateIORequest(port, sizeof(*io)))) {
            if (!OpenDevice((STRPTR)"clipboard.device", 0, (struct IORequest *)io, 0)) {
                io->io_Command = CMD_WRITE;
                io->io_Data = (STRPTR)buf;
                io->io_Length = len;
                io->io_Offset = 0;
                io->io_ClipID = 0;
                if (!DoIO((struct IORequest *)io) && io->io_Actual == len) {
                    io->io_Command = CMD_UPDATE;
                    if (!DoIO((struct IORequest *)io)) {
                        printf("clipfile: %ld bytes on unit 0\n", (long)len);
                        rc = 0;
                    }
                }
                CloseDevice((struct IORequest *)io);
            }
            DeleteIORequest((struct IORequest *)io);
        }
        DeleteMsgPort(port);
    }
    free(buf);
    if (rc)
        printf("clipfile: writing the clipboard failed\n");
    return rc;
}
