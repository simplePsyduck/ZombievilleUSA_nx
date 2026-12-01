/* zv1_shims.c -- imports of libunity/libmono that the runtime's bionic layer
 * does not cover. Each is a bionic-ABI shim named b_<symbol> (found by
 * tools/gen_imports.py): the smallest honest answers. MIT. */
#include <stdint.h>
#include <stddef.h>

#include "bionic.h"

/* Mono's and Unity's float classification: the C99 function, not newlib's macro */
int b_isnan(double x) { return x != x; }

/* The scheduling policy of a new thread: Horizon schedules by priority only. */
int b_pthread_attr_setschedpolicy(void *attr, int policy) {
  (void)attr; (void)policy;
  return 0;
}

/* Unity's software splash locks the window for pixel access; GL draws here. A
 * failed lock is the answer a phone gives for a window that already has an
 * EGL surface. */
int b_ANativeWindow_lock(void *window, void *out_buffer, void *in_out_dirty) {
  (void)window; (void)out_buffer; (void)in_out_dirty;
  return -1;
}
int b_ANativeWindow_unlockAndPost(void *window) {
  (void)window;
  return -1;
}

/* ---- the NativeActivity input path of Unity 4.7 (libmain / libunity) ----
 * libmain.so is Unity 4's NativeActivity glue and libunity.so can read touches
 * from an AInputQueue; both import the NDK input functions. This port plays the
 * Java UnityPlayer instead of a NativeActivity (see zv1_boot.c): touches go in
 * through UnityPlayer.nativeInjectEvent, and libmain's ANativeActivity_onCreate
 * is never run, so there is no queue and no event for these to be asked about.
 * They exist so the libraries bind, and answer "nothing there". */
#include <stddef.h>
#include <stdint.h>

void b_AInputQueue_attachLooper(void *q, void *looper, int ident, void *cb, void *data) {}
void b_AInputQueue_detachLooper(void *q) {}
void b_AInputQueue_finishEvent(void *q, void *ev, int handled) {}
int32_t b_AInputQueue_getEvent(void *q, void **out) {
  if (out)
    *out = NULL;
  return -1; /* no event */
}
int32_t b_AInputQueue_preDispatchEvent(void *q, void *ev) { return 0; }

int32_t b_AInputEvent_getSource(const void *e) { return 0; }
int32_t b_AMotionEvent_getAction(const void *e) { return 0; }
int32_t b_AMotionEvent_getFlags(const void *e) { return 0; }
int32_t b_AMotionEvent_getMetaState(const void *e) { return 0; }
int32_t b_AMotionEvent_getEdgeFlags(const void *e) { return 0; }
int64_t b_AMotionEvent_getDownTime(const void *e) { return 0; }
int64_t b_AMotionEvent_getEventTime(const void *e) { return 0; }
size_t b_AMotionEvent_getPointerCount(const void *e) { return 0; }
int32_t b_AMotionEvent_getPointerId(const void *e, size_t i) { return 0; }
float b_AMotionEvent_getX(const void *e, size_t i) { return 0.0f; }
float b_AMotionEvent_getY(const void *e, size_t i) { return 0.0f; }
float b_AMotionEvent_getPressure(const void *e, size_t i) { return 0.0f; }
float b_AMotionEvent_getSize(const void *e, size_t i) { return 0.0f; }
float b_AMotionEvent_getTouchMajor(const void *e, size_t i) { return 0.0f; }
float b_AMotionEvent_getTouchMinor(const void *e, size_t i) { return 0.0f; }
float b_AMotionEvent_getToolMajor(const void *e, size_t i) { return 0.0f; }
float b_AMotionEvent_getToolMinor(const void *e, size_t i) { return 0.0f; }
float b_AMotionEvent_getOrientation(const void *e, size_t i) { return 0.0f; }
float b_AMotionEvent_getXPrecision(const void *e) { return 0.0f; }
float b_AMotionEvent_getYPrecision(const void *e) { return 0.0f; }
size_t b_AMotionEvent_getHistorySize(const void *e) { return 0; }
int64_t b_AMotionEvent_getHistoricalEventTime(const void *e, size_t h) { return 0; }
float b_AMotionEvent_getHistoricalX(const void *e, size_t p, size_t h) { return 0.0f; }
float b_AMotionEvent_getHistoricalY(const void *e, size_t p, size_t h) { return 0.0f; }
float b_AMotionEvent_getHistoricalPressure(const void *e, size_t p, size_t h) { return 0.0f; }
float b_AMotionEvent_getHistoricalSize(const void *e, size_t p, size_t h) { return 0.0f; }

/* float classification, the C99 function. The numbering is bionic's (FreeBSD's):
 * FP_INFINITE 0x01, FP_NAN 0x02, FP_NORMAL 0x04, FP_SUBNORMAL 0x08, FP_ZERO 0x10 --
 * not newlib's (NAN 0, INFINITE 1, ZERO 2, SUBNORMAL 3, NORMAL 4). libunity's physics
 * tests "is finite" as `__fpclassifyf(x) & 3 == 0` (read from its code: tst r0, #3 after
 * each call), so with newlib's numbers every 0.0 -- a collider's centre, say -- came
 * out as non-finite, and every collider was reported "illegal". */
int b___fpclassifyf(float x) {
  union { float f; uint32_t u; } v = {x};
  uint32_t e = (v.u >> 23) & 0xff, m = v.u & 0x7fffff;
  if (e == 0xff)
    return m ? 0x02 : 0x01;
  if (e == 0)
    return m ? 0x08 : 0x10;
  return 0x04;
}
