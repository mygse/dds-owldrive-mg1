/* Thin host-test front-end for headlight_hsfz_run: same CLI as the old worker, so
 * tools/test_flm2_gateway.py drives it unchanged and validates the UDS frames on the PC. */
#include "headlight_hsfz.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    const char *host = 0, *ecu = "both", *cmd = "read";
    unsigned port = 6801; int value = 0;
    for (int i = 1; i < argc; ++i) {
        if      (!strcmp(argv[i], "--host")  && i + 1 < argc) host  = argv[++i];
        else if (!strcmp(argv[i], "--port")  && i + 1 < argc) port  = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ecu")   && i + 1 < argc) ecu   = argv[++i];
        else if (!strcmp(argv[i], "--cmd")   && i + 1 < argc) cmd   = argv[++i];
        else if (!strcmp(argv[i], "--value") && i + 1 < argc) value = atoi(argv[++i]);
    }
    if (!host) {
        fprintf(stderr, "usage: %s --host IP [--port P] --ecu 43|44|both "
                        "--cmd read|set|up|down|reference|stop [--value TENTHS_DEG]\n", argv[0]);
        return 2;
    }
    char out[512];
    headlight_hsfz_run(host, port, ecu, cmd, value, out, sizeof out, 0);
    fputs(out, stdout);
    return 0;
}
