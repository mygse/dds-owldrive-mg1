#ifndef HEADLIGHT_HSFZ_H
#define HEADLIGHT_HSFZ_H
#include <signal.h>   /* sig_atomic_t */

#ifdef __cplusplus
extern "C" {
#endif

/* In-process FLM2 LWR control over HSFZ — no child process, no MOST (folded out of the old
 * headlight-worker-qnx so the plugin needs no separate QNX executable).
 *   host/port : diagnostic gateway (HSFZ/TCP).
 *   ecu_s     : "43"|"left" , "44"|"right" , or "both".
 *   cmd       : read|set|up|down|reference|stop.
 *   value     : tenths-of-a-degree for set/up/down.
 *   out       : human-readable result lines are appended here (NUL-terminated, <= outcap).
 *   running   : if non-NULL, the I/O loops run while *running != 0; set it 0 from another
 *               thread to cancel promptly (checked at <=100 ms granularity).
 * Returns 0 when the command sequence completed (per-ECU errors are reported in `out`),
 * or <0 on a fatal transport failure (e.g. gateway unreachable). */
int headlight_hsfz_run(const char *host, unsigned port, const char *ecu_s, const char *cmd,
                       int value, char *out, unsigned outcap, volatile sig_atomic_t *running);

#ifdef __cplusplus
}
#endif

#endif
