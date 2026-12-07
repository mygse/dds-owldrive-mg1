/* Host test front-end for health_scan_run: drive-able by tools/test_healthdeck_gateway.py. */
#include "health_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    const char *host = 0; unsigned port = 6801; int i, full = 1;
    for (i = 1; i < argc; ++i) {
        if      (!strcmp(argv[i], "--host") && i+1 < argc) host = argv[++i];
        else if (!strcmp(argv[i], "--port") && i+1 < argc) port = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--primary")) full = 0;
    }
    if (!host) { fprintf(stderr, "usage: %s --host IP [--port P]\n", argv[0]); return 2; }
    char buf[6144];
    health_scan_mode(full);
    health_scan_run(host, port, buf, sizeof buf, 0);
    fputs(buf, stdout);
    return 0;
}
