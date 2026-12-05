/* Host-test front-end for xdrive_g30_run: lets tools/test_xdrivecontrol_gateway.py drive the REAL
 * compiled worker against a mock DSC/DME/EGS HSFZ gateway on the PC (NO CAR). Same transport+decode
 * the plugin folds in (hsfz_core.c + xdrive_g30.c). Prints "rc=<n>" then the one-line UI text so the
 * Python harness can assert both the result string and (via recorded requests) the exact UDS frames.
 * Host-only (gcc + pthread not needed; single-threaded one-shot). */
#include "xdrive_g30.h"
#include "hsfz_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    const char *host = "127.0.0.1", *action = "status";
    unsigned port = 6801, value = 1;
    for (int i = 1; i < argc; ++i) {
        if      (!strcmp(argv[i], "--host")   && i + 1 < argc) host   = argv[++i];
        else if (!strcmp(argv[i], "--port")   && i + 1 < argc) port   = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--action") && i + 1 < argc) action = argv[++i];
        else if (!strcmp(argv[i], "--value")  && i + 1 < argc) value  = (unsigned)atoi(argv[++i]);
    }
    hsfz_set_cancel(0);   /* run-forever + SIGPIPE ignored, exactly as the plugin worker thread sets up */

    int act = !strcmp(action, "set") ? XDRIVE_ACTION_SET : XDRIVE_ACTION_STATUS;
    char out[256];
    int rc = xdrive_g30_run(host, port, act, value, out, sizeof out);
    printf("rc=%d\n", rc);
    fputs(out, stdout);
    if (out[0]) fputc('\n', stdout);
    return 0;
}
