/* Test aid for the ARexx port without a Rexx interpreter (the mainline
 * nightlies have RX and rexxsyslib.library, but no RexxMast/Regina):
 *   rexxsend PORT/A,COMMAND/A/F
 * sends COMMAND to PORT as ARexx does (RXCOMM with RXFF_RESULT) and prints
 * "rc=<rc> result=<result>". Return code: the command's RC. */
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/rexxsyslib.h>
#include <rexx/storage.h>
#include <rexx/errors.h>

struct RxsLib *RexxSysBase;

int main(void)
{
    IPTR a[2] = {0, 0};
    struct RDArgs *rd = ReadArgs((STRPTR)"PORT/A,COMMAND/A/F", a, NULL);
    struct MsgPort *reply, *port;
    struct RexxMsg *msg;
    LONG rc = RETURN_FAIL;
    if (!rd) {
        PrintFault(IoErr(), (STRPTR)"rexxsend");
        return RETURN_FAIL;
    }
    if (!(RexxSysBase = (struct RxsLib *)OpenLibrary((STRPTR)"rexxsyslib.library", 0))) {
        printf("rexxsend: no rexxsyslib.library\n");
        FreeArgs(rd);
        return RETURN_FAIL;
    }
    reply = CreateMsgPort();
    msg = reply ? CreateRexxMsg(reply, NULL, NULL) : NULL;
    if (msg) {
        msg->rm_Args[0] = (IPTR)CreateArgstring((STRPTR)a[1], strlen((char *)a[1]));
        msg->rm_Action = RXCOMM | RXFF_RESULT;
        Forbid();
        port = FindPort((STRPTR)a[0]);
        if (port)
            PutMsg(port, &msg->rm_Node);
        Permit();
        if (!port)
            printf("rexxsend: no port %s\n", (char *)a[0]);
        else {
            WaitPort(reply);
            GetMsg(reply);
            rc = msg->rm_Result1;
            printf("rc=%ld result=%s\n", (long)rc,
                   rc == 0 && msg->rm_Result2 ? (char *)msg->rm_Result2 : "");
            if (rc == 0 && msg->rm_Result2)
                DeleteArgstring((UBYTE *)msg->rm_Result2);
        }
        DeleteArgstring((UBYTE *)msg->rm_Args[0]);
        DeleteRexxMsg(msg);
    }
    if (reply) DeleteMsgPort(reply);
    CloseLibrary((struct Library *)RexxSysBase);
    FreeArgs(rd);
    return rc < 0 ? RETURN_FAIL : (int)rc;
}
