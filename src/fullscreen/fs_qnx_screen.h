/* fs_qnx_screen.h - the small part of the QNX Screen windowing interface that the OwlDrive full-screen renderer calls.
 *
 * Written for OwlDrive (DDS Performance), 2026-12-05. The head unit's libscreen.so.1 provides these functions; the
 * QNX SDP 6.5 compiler we build with has no header for them, so the ones we use are declared here. Function names and
 * signatures are those of the QNX Screen API (QNX Software Systems documentation: screen_create_context,
 * screen_create_window_type, ...). The property numbers are the ones the head unit's library uses.
 *
 * Only what fs_render_main.c needs: one application window with two RGBA buffers. */
#ifndef FS_QNX_SCREEN_H
#define FS_QNX_SCREEN_H

#ifdef __cplusplus
extern "C" {
#endif

/* opaque handles */
typedef void *screen_context_t;
typedef void *screen_window_t;
typedef void *screen_buffer_t;
typedef void *screen_display_t;

/* context and window kinds */
enum { SCREEN_APPLICATION_CONTEXT = 0 };
enum { SCREEN_APPLICATION_WINDOW = 0 };

/* properties (window, buffer and context) */
enum {
    SCREEN_PROPERTY_DISPLAY        = 11,   /* window: the display it is shown on */
    SCREEN_PROPERTY_FORMAT         = 14,   /* window: pixel format */
    SCREEN_PROPERTY_ID_STRING      = 20,   /* window: name other programs find it by */
    SCREEN_PROPERTY_POINTER        = 34,   /* buffer: address of the pixels */
    SCREEN_PROPERTY_POSITION       = 35,   /* window: x, y */
    SCREEN_PROPERTY_RENDER_BUFFERS = 37,   /* window: its buffers */
    SCREEN_PROPERTY_SOURCE_SIZE    = 40,   /* window: width, height of the source area */
    SCREEN_PROPERTY_VISIBLE        = 43,   /* window: 0 / 1 */
    SCREEN_PROPERTY_USAGE          = 48,   /* window: how the buffers are used (flags below) */
    SCREEN_PROPERTY_ZORDER         = 54,   /* window: stacking order */
    SCREEN_PROPERTY_STRIDE         = 58,   /* buffer: bytes per row */
    SCREEN_PROPERTY_DISPLAY_COUNT  = 59,   /* context: number of displays */
    SCREEN_PROPERTY_DISPLAYS       = 60    /* context: the display handles */
};

enum { SCREEN_FORMAT_RGBA8888 = 8 };
enum { SCREEN_USAGE_NATIVE = 1, SCREEN_USAGE_WRITE = 4 };

/* Stacking order used when BMW's layer manager is not available: above the factory HMI window. */
enum { FS_ZORDER_ABOVE_HMI = 2000 };

int screen_create_context(screen_context_t *context, int flags);
int screen_destroy_context(screen_context_t context);
int screen_get_context_property_iv(screen_context_t context, int property, int *value);
int screen_get_context_property_pv(screen_context_t context, int property, void **value);

int screen_create_window_type(screen_window_t *window, screen_context_t context, int type);
int screen_destroy_window(screen_window_t window);
int screen_create_window_group(screen_window_t window, const char *name);
int screen_create_window_buffers(screen_window_t window, int count);
int screen_set_window_property_iv(screen_window_t window, int property, const int *value);
int screen_set_window_property_cv(screen_window_t window, int property, int length, const char *value);
int screen_set_window_property_pv(screen_window_t window, int property, void **value);
int screen_get_window_property_pv(screen_window_t window, int property, void **value);
int screen_post_window(screen_window_t window, screen_buffer_t buffer, int count, const int *dirty_rectangles, int flags);

int screen_get_buffer_property_pv(screen_buffer_t buffer, int property, void **value);
int screen_get_buffer_property_iv(screen_buffer_t buffer, int property, int *value);

#ifdef __cplusplus
}
#endif
#endif
