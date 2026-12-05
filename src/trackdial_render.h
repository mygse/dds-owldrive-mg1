#ifndef TRACKDIAL_RENDER_H
#define TRACKDIAL_RENDER_H
#include "trackdeck_data.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Map gauge i's live value -> fill STEP (0..TD_STEPS) + value text. 1 = fresh (txt="value unit"),
 * 0 = stale (txt="--", step=0). image = TD_BAR_FIRST + (step ? palette*TD_STEPS + step : 0). Host-testable. */
int trackdial_compute(const track_frame *f, unsigned i, unsigned *step, char *txt, unsigned cap);
#ifdef __cplusplus
}
#endif
#endif
