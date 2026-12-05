#ifndef ENGINE_DIAL_RENDER_H
#define ENGINE_DIAL_RENDER_H
#include "engine_data.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Map gauge i's live value -> fill STEP (*step, 0..ED_STEPS) + value text (txt[cap]).
 * Returns 1 when the gauge is connected+fresh (txt = "value unit"), else 0 (txt="--", *step=0).
 * The caller turns the step into an ImageID: image = ED_BAR_FIRST + (step ? palette*ED_STEPS + step : 0)
 * (step 0 = the shared empty base frame). Pure C, no framework — host-testable. Ranges/order come from
 * engine_dial_tables.h (generated). */
int engine_dial_compute(const engine_frame *f, unsigned i, unsigned *step, char *txt, unsigned cap);
#ifdef __cplusplus
}
#endif
#endif
