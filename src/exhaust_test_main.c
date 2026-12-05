/* Host-test front-end for exhaust_flap_run: lets tools/test_exhaust_gateway.py drive the REAL compiled
 * worker against a mock DME HSFZ gateway on the PC (NO CAR). Prints "rc=<n>" then the UI line so the
 * harness can assert both the result string and (via recorded requests) the exact UDS frame sent. */
#include "exhaust_flap.h"
#include "hsfz_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    const char *host = "127.0.0.1", *mode = "auto";
    unsigned port = 6801;
    for (int i = 1; i < argc; ++i) {
        if      (!strcmp(argv[i], "--host") && i + 1 < argc) host = argv[++i];
        else if (!strcmp(argv[i], "--port") && i + 1 < argc) port = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--mode") && i + 1 < argc) mode = argv[++i];
    }
    hsfz_set_cancel(0);
    int m = !strcmp(mode, "open") ? EXHAUST_OPEN : !strcmp(mode, "closed") ? EXHAUST_CLOSED : EXHAUST_AUTO;
    char out[256];
    int rc = exhaust_flap_run(host, port, m, out, sizeof out);
    printf("rc=%d\n", rc);
    fputs(out, stdout);
    if (out[0]) fputc('\n', stdout);
    return 0;
}
