#ifndef XDRIVE_G30_H
#define XDRIVE_G30_H
#include <unistd.h>

/* Final G30 xDrive Owl worker (folded into the plugin .so). See xdrive_g30.c + the project notes.
 * extern "C" so the C++ plugin (libXDriveOwl.cpp) links to the C worker's unmangled symbol —
 * matches hsfz_core.h / engine_data.h; without it the caller references a mangled name that the
 * C object never defines (unresolved at runtime). */
#ifdef __cplusplus
extern "C" {
#endif

enum { XDRIVE_ACTION_STATUS = 1, XDRIVE_ACTION_SET = 2 };

/* value (SET only): 0 = rear-wheel drive, 1 = all-wheel drive. Fills out[cap] with a UI result line; returns 0 ok, <0 problem. */
int xdrive_g30_run(const char *host, unsigned port, int action, unsigned value, char *out, unsigned cap);

static inline void xdrive_close(int fd) { if (fd >= 0) close(fd); }

#ifdef __cplusplus
}
#endif

#endif
