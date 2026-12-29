/* exhaust_flap.c — OEM exhaust-flap IOControl worker for the ExhaustOwl plugin. Sends the ungated factory
 * UDS 2F 60 FD IOControlByIdentifier to the DME (0x12) and confirms the 6F 60 FD positive ack. Bytes are
 * exactly our KEY FACT / iDriveDeck's exhaust_flap_worker.c (00 auto / 03 14 FE open / 03 23 28 closed).
 * READ nothing persistent; ONE OEM write per invocation. Reuses hsfz_core; integer-only, no soft-FP. */
#define _POSIX_C_SOURCE 200809L
#include "hsfz_core.h"
#include "exhaust_flap.h"
#include <unistd.h>   /* close */

enum { DME = 0x12 };

int exhaust_flap_run(const char *host, unsigned port, int mode, char *out, unsigned cap) {
    unsigned pos = 0;
    if (cap) out[0] = 0;

    static const unsigned char R_AUTO[]   = {0x2f, 0x60, 0xfd, 0x00};
    static const unsigned char R_OPEN[]   = {0x2f, 0x60, 0xfd, 0x03, 0x14, 0xfe};
    static const unsigned char R_CLOSED[] = {0x2f, 0x60, 0xfd, 0x03, 0x23, 0x28};
    static const unsigned char ACK[]      = {0x6f, 0x60, 0xfd};

    const unsigned char *req; unsigned reqlen; const char *done;
    switch (mode) {
        case EXHAUST_OPEN:   req = R_OPEN;   reqlen = (unsigned)sizeof R_OPEN;   done = "Confirmed: exhaust open.";   break;
        case EXHAUST_CLOSED: req = R_CLOSED; reqlen = (unsigned)sizeof R_CLOSED; done = "Confirmed: exhaust closed."; break;
        case EXHAUST_AUTO:
        default:             req = R_AUTO;   reqlen = (unsigned)sizeof R_AUTO;   done = "Confirmed: exhaust auto.";   break;
    }

    int fd = hsfz_connect(host, port);
    if (fd < 0) { hsfz_emit(out, cap, &pos, "Diagnostic gateway unavailable."); return -1; }

    unsigned nrc = 0;
    unsigned char rep[16];
    int n = hsfz_exchange(fd, DME, req, reqlen, ACK, 3, rep, sizeof rep, 1600, &nrc);
    if (n == -2) { hsfz_emit(out, cap, &pos, "DME refused the flap request (NRC %02X).", nrc); close(fd); return -1; }
    if (n < 3)   { hsfz_emit(out, cap, &pos, "No response from the DME (flap)."); close(fd); return -1; }

    hsfz_emit(out, cap, &pos, "%s", done);
    close(fd);
    return 0;
}
