#ifndef EXHAUST_FLAP_H
#define EXHAUST_FLAP_H
#include <unistd.h>

/* Exhaust-flap control worker (folded into the ExhaustOwl plugin .so). OEM UDS IOControlByIdentifier
 * 2F 60 FD @ the DME (0x12) — the same ungated factory actuation our KEY FACT records and iDriveDeck uses:
 *   AUTO (return control to ECU) = 2F 60 FD 00
 *   OPEN  (short-term adjust)     = 2F 60 FD 03 14 FE
 *   CLOSED(short-term adjust)     = 2F 60 FD 03 23 28
 * positive ack prefix = 6F 60 FD. OPEN/CLOSED hold until AUTO returns control. No gating (muffler valve;
 * harmless to actuate any time). One UDS write through hsfz_exchange; integer-only, soft-FP-free. */
#ifdef __cplusplus
extern "C" {
#endif

enum { EXHAUST_AUTO = 0, EXHAUST_OPEN = 1, EXHAUST_CLOSED = 2 };

/* Issue the IOControl for `mode`. Fills out[cap] with a one-line UI result; returns 0 = the engine unit has confirmed it, <0 = not confirmed. */
int exhaust_flap_run(const char *host, unsigned port, int mode, char *out, unsigned cap);

#ifdef __cplusplus
}
#endif
#endif
