/* zv1_boot.c -- plays the part of Zombieville USA's activity and UnityPlayer, for
 * Unity 4.7.2f1.
 *
 * The APK declares a UnityPlayerNativeActivity: libmain.so is Unity 4's
 * NativeActivity glue (ANativeActivity_onCreate) and libunity can read an
 * AInputQueue. libunity also registers the whole Java-side UnityPlayer interface
 * (initJni, nativeFile, nativeRecreateGfxState, nativeRender, nativeInjectEvent
 * ...), which is what UnityPlayerActivity -- the Java-driven mode of the same
 * player -- uses, and what this port drives, as the Zombieville USA 2 port does
 * for Unity 4.7. libmain's onCreate is not run. (Fallback if that fails on a
 * console: run it as SoulCalibur_nx runs its NativeActivity, sc_activity.c.) Structure and order from the Crossy Road
 * port's dcr_boot.c (Unity 5.6.4f1); the natives are this APK's own.
 *
 * The Java player's start, in its order, and what happens here:
 *   System.loadLibrary("main")   libmain's JNI_OnLoad (the CPU check), which
 *                          forwards to libunity's; libunity RegisterNatives
 *                          the UnityPlayer methods (the runtime records them:
 *                          jni_native). When nothing is registered after
 *                          libmain's, libunity's own JNI_OnLoad is called.
 *   initJni(Context)       the activity
 *   nativeFile(apkPath)    where the game's data is: the APK
 *   nativeInitWWW(Class)
 *   surfaceChanged         nativeRecreateGfxState(Surface): libunity makes
 *                          its own EGL context on the window the runtime hands
 *                          ANativeWindow_fromSurface
 *   onResume / focus       nativeResume, nativeFocusChanged(true)
 *   render thread          nativeRender() until it returns false
 *   touch                  nativeInjectEvent(MotionEvent)   (dcr_input.c)
 *   HOME / sleep           nativeFocusChanged(false), nativePause
 *   exit                   nativePause, nativeDone
 * This (the main) thread IS Unity's render thread ("UnityMain"): the whole
 * frame, scripts included, runs inside nativeRender(). Before each frame the
 * engine's own looper is
 * drained (jni_looper_run_engine). MIT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "zv1.h"
#include "config.h"
#include "dcr_config.h"
#include "dcr_input.h"
#include "dcr_jni_unity.h"
#include "dcr_path.h"
#include "error.h"
#include "gl_layer.h"
#include "rt_window.h"
#include "jit_arena.h"
#include "rt_applet.h"
#include "rt_boot.h"
#include "so_util.h"
#include "util.h"
#include "watchdog.h"

void dcr_watchdog_start(void);
void dcr_boost_poll(void);
/* dcr_audio.c: FMOD's Java output device, played through audout */
void dcr_audio_fmod_start(JObj *device);
void dcr_audio_fmod_stop(void);
void dcr_boost_launch_end(void);
extern volatile int g_dcr_quit_requested;  /* Activity.finish / Application.Quit (jni_android.c) */
extern volatile int g_dcr_restart_requested; /* Application.Quit: start again, do not close */

typedef jint (*fn_onload)(void *vm, void *reserved);
typedef void (*fn_obj)(void *env, void *thiz, void *a);
typedef void (*fn_gfx)(void *env, void *thiz, void *surface);  /* 4.7: nativeRecreateGfxState(Surface) */
typedef void (*fn_resize)(void *env, void *thiz, jint a, jint b, jint c, jint d);
typedef void (*fn_v)(void *env, void *thiz);
typedef jboolean (*fn_z)(void *env, void *thiz);
typedef void (*fn_vz)(void *env, void *thiz, jboolean a);

static struct {
  fn_obj init_jni, file, init_www, init_webreq;
  fn_gfx recreate_gfx;
  fn_resize resize;
  fn_v resume, done;
  fn_z render, pause;
  fn_vz focus;
} U;

static void *g_thiz, *g_ctx, *g_surface;
static int g_resumed;
static volatile uint64_t g_frames_done;

/* for the watchdog (the runtime's watchdog.c) */
uint64_t dcr_boot_frames(void) { return g_frames_done; }

static void *native(const char *name, int required) {
  void *p = jni_native(ZV1_PLAYER, name);
  if (!p && required)
    debugPrintf("[boot] MISSING required native %s\n", name);
  else if (p)
    debugPrintf("[boot]   %-26s libunity+0x%lx\n", name,
                (unsigned long)((uintptr_t)p - (uintptr_t)unity_mod.load_virtbase));
  return p;
}

/* ------------------------------------------------------------- NativeLoader */
/* Unity 4's libmain.so does not load libunity itself: its JNI_OnLoad asks the
 * Java class com.unity3d.player.NativeLoader to (load(String path): a
 * System.load, which runs libunity's JNI_OnLoad -- the call that registers the
 * UnityPlayer natives). libunity is already mapped and bound here; this answers
 * "loaded" and runs its JNI_OnLoad once. */
jvalue zv1_h_nativeloader_load(JObj *self, const jvalue *a, const JMethod *m) {
  static int done;
  (void)self, (void)m;
  debugPrintf("[boot] NativeLoader.load(%s)\n", a[0].l ? jni_utf(a[0].l) : "(null)");
  if (!done) {
    done = 1;
    fn_onload u = (fn_onload)so_try_find_addr_rx(&unity_mod, "JNI_OnLoad");
    if (u)
      debugPrintf("[boot] libunity JNI_OnLoad -> 0x%lx\n", (unsigned long)u(g_jni_vm, NULL));
  }
  return jv_z(1);
}

jvalue zv1_h_nativeloader_unload(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_z(1);
}

/* ------------------------------------------------------------- screen size */
static volatile int g_resize_pending;

static void do_resize(void) {
  int vw, vh;
  dcr_window_size(&vw, &vh);
  if (!U.resize) {
    debugPrintf("[boot] no nativeResize registered\n");
    return;
  }
  debugPrintf("[boot] nativeResize(%d, %d, %d, %d)\n", vw, vh, vw, vh);
  U.resize(g_jni_env, g_thiz, vw, vh, vw, vh);
}

/* UnityPlayer.triggerResizeCall(): the engine asks the player to send its size
 * again (after Screen.SetResolution, say). Done by the frame loop, not inside
 * the call. UnityPlayer.setScreenSize(w, h, fullscreen): a request to change the
 * resolution; the surface here is the console's, so it is noted and the size is
 * sent again. */
jvalue zv1_h_triggerResizeCall(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  g_resize_pending = 1;
  return jv_none();
}

jvalue zv1_h_setScreenSize(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  debugPrintf("[boot] setScreenSize(%d, %d, fullscreen %d) requested: the surface stays the console's\n",
              (int)a[0].i, (int)a[1].i, (int)a[2].z);
  g_resize_pending = 1;
  return jv_none();
}

/* ------------------------------------------------------------- lifecycle */
/* In Unity 4 the Java UnityPlayer makes FMOD's output device itself (a
 * FMODAudioDevice, started in onResume and stopped in onPause); the native side
 * only registers the natives that device's thread calls (fmodGetInfo, fmodProcess)
 * and asks for a restart (UnityPlayer.restartFMODAudioDevice). Unity 5 asks for the
 * device from native code instead. dcr_audio.c is that thread. */
static volatile int g_audio_restart;

jvalue zv1_h_restartFMOD(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  g_audio_restart = 1; /* done by the frame loop: this may run on the audio thread itself */
  return jv_none();
}

static void do_resume(void) {
  if (g_resumed)
    return;
  dcr_audio_fmod_start(jni_singleton("org/fmod/FMODAudioDevice"));
  debugPrintf("[boot] nativeResume, nativeFocusChanged(true)\n");
  if (U.resume)
    U.resume(g_jni_env, g_thiz);
  if (U.focus)
    U.focus(g_jni_env, g_thiz, 1);
  g_resumed = 1;
}

static void do_pause(void) {
  if (!g_resumed)
    return;
  debugPrintf("[boot] nativeFocusChanged(false), nativePause\n");
  dcr_input_release_all(); /* nothing stays held while the game is away */
  if (U.focus)
    U.focus(g_jni_env, g_thiz, 0);
  if (U.pause)
    U.pause(g_jni_env, g_thiz);
  dcr_audio_fmod_stop();
  g_resumed = 0;
}

/* HOME, sleep, an overlay: rt_applet.c calls these from rt_applet_poll in the
 * frame loop (it writes out the log ring and stops the game's clocks around
 * them). */
void port_focus_lost(void) { do_pause(); }
void port_focus_gained(void) { do_resume(); }

static int resolve_natives(void) {
  debugPrintf("[boot] UnityPlayer natives:\n");
  U.init_jni = (fn_obj)native("initJni", 1);
  U.recreate_gfx = (fn_gfx)native("nativeRecreateGfxState", 1);
  U.render = (fn_z)native("nativeRender", 1);
  U.file = (fn_obj)native("nativeFile", 0);
  U.resume = (fn_v)native("nativeResume", 0);
  U.pause = (fn_z)native("nativePause", 0);
  U.done = (fn_v)native("nativeDone", 0);
  U.focus = (fn_vz)native("nativeFocusChanged", 0);
  U.init_www = (fn_obj)native("nativeInitWWW", 0);
  U.resize = (fn_resize)native("nativeResize", 0);
  return (U.init_jni && U.recreate_gfx && U.render) ? 0 : -1;
}

/* System.loadLibrary("main"): libmain's JNI_OnLoad, which forwards to libunity's */
static int load_engine(void) {
  fn_onload m = (fn_onload)so_try_find_addr_rx(&main_mod, "JNI_OnLoad");
  if (m)
    debugPrintf("[boot] libmain JNI_OnLoad -> 0x%lx\n", (unsigned long)m(g_jni_vm, NULL));
  else
    debugPrintf("[boot] libmain has no JNI_OnLoad\n");
  if (!jni_native(ZV1_PLAYER, "nativeRender")) {
    fn_onload u = (fn_onload)so_try_find_addr_rx(&unity_mod, "JNI_OnLoad");
    if (u)
      debugPrintf("[boot] libunity JNI_OnLoad (libmain did not forward) -> 0x%lx\n",
                  (unsigned long)u(g_jni_vm, NULL));
  }
  return resolve_natives();
}

/* ---------------------------------------------------- quit and restart */
/* The pause screen's Quit: the game ends as it always did -- its own save,
 * nativePause, nativeDone -- and then the title starts again from the
 * beginning instead of the app closing. jni_android.c sets
 * g_dcr_restart_requested from UnityPlayer.quit().
 *
 * Every way the process can end asks here first: the tail of the frame loop,
 * the 5 s backstop, and the runtime's exit()/_exit (bionic_core.c,
 * end_process), because the engine's own Quit can reach _exit() on a thread of
 * its own before the frame loop's tail is even reached. appletRestartProgram
 * relaunches the installed title (the call dcr_setup.c's NRO update restarts
 * with). Started from a homebrew menu instead, where that call is refused, the
 * same NRO goes to the loader with envSetNextLoad, which starts it when this
 * process is gone. 1: the game is on its way back (the process must end);
 * 0: not a Quit, or no way to start again -- the process ends as before. */
static int g_restart_tried;
int port_exit_restart(void) {
  if (!g_dcr_restart_requested || g_restart_tried)
    return 0;
  g_restart_tried = 1;
  debugPrintf("[boot] Quit: starting the game again\n");
  Result rc = appletRestartProgram(NULL, 0);
  if (R_SUCCEEDED(rc)) {
    debugPrintf("[boot] the title is starting again (appletRestartProgram)\n");
    log_flush_ring();
    return 1;
  }
  debugPrintf("[boot] appletRestartProgram refused (0x%x)\n", (unsigned)rc);
  char nro[192];
  if (rt_boot_icon_nro(nro, sizeof nro) == 0 && envHasNextLoad()) {
    char path[200];
    snprintf(path, sizeof path, "sdmc:%s", nro);
    Result nr = envSetNextLoad(path, "");
    if (R_SUCCEEDED(nr)) {
      debugPrintf("[boot] the loader will start %s again\n", path);
      log_flush_ring();
      return 1;
    }
    debugPrintf("[boot] envSetNextLoad(%s) failed (0x%x)\n", path, (unsigned)nr);
  }
  debugPrintf("[boot] this game cannot start again here: closing\n");
  log_flush_ring();
  return 0;
}

/* ------------------------------------------------------------- exit */
static void exit_guard(void *arg) {
  (void)arg;
  svcSleepThread(5000000000ll);
  debugPrintf("[boot] the game did not close within 5 s: ending the process\n");
  port_exit_restart(); /* a Quit still starts the title again */
  log_flush_ring();
  svcExitProcess();
}

static void exit_guard_start(void) {
  static Thread t;
  if (R_FAILED(threadCreate(&t, exit_guard, NULL, NULL, 0x4000, 0x2B, -2)) || R_FAILED(threadStart(&t)))
    debugPrintf("[boot] no exit backstop thread\n");
}

static void report(uint64_t frames) {
  static u64 last_tick;
  static unsigned long last_presented;
  u64 tick = armGetSystemTick();
  unsigned long presented = (unsigned long)dcr_gl_frames();
  double fps = last_tick ? (double)(presented - last_presented) * 1e9 /
                               (double)armTicksToNs(tick - last_tick)
                         : 0.0;
  last_tick = tick;
  last_presented = presented;
  debugPrintf("[boot] frame %llu (presented %lu, %.1f fps; %d Java objects, JIT arena %u KB used)\n",
              (unsigned long long)frames, presented, fps, jni_live_objects(), (unsigned)jit_used_kb());
  jni_report_live(150); /* a class that keeps growing is the leak */
  dcr_mono_report();
}

/* ------------------------------------------------------------- boot */
int zv1_boot_run(void) {
  jni_init();
  jni_looper_bind_engine(); /* this thread plays UnityMain: Handler() here posts to it */
  dcr_watchdog_start();     /* log flushing + hang reports from here on */
  if (load_engine() != 0)
    fatal_error("The engine did not start (see debug.log).\n\n"
                "Check that libmain.so, libunity.so and libmono.so come from the same\n"
                "copy of Zombieville USA (Unity 4.7) as game.apk.");

  dcr_input_init();
  g_thiz = jni_singleton(ZV1_PLAYER);
  g_ctx = jni_singleton(ZV1_ACTIVITY);
  g_surface = jni_singleton("android/view/Surface");

  debugPrintf("[boot] initJni\n");
  U.init_jni(g_jni_env, g_thiz, g_ctx);
  debugPrintf("[boot] initJni returned\n");
  if (U.file) {
    JObj *apk = jni_str(DCR_ANDROID_APK); /* dcr_path.c maps it to game.apk */
    debugPrintf("[boot] nativeFile(%s)\n", DCR_ANDROID_APK);
    U.file(g_jni_env, g_thiz, apk);
    jni_release(apk);
  }
  if (U.init_www)
    U.init_www(g_jni_env, g_thiz, jni_class("com/unity3d/player/WWW")->obj);

  debugPrintf("[boot] nativeRecreateGfxState(surface)\n");
  U.recreate_gfx(g_jni_env, g_thiz, g_surface);
  /* UnityPlayer.surfaceChanged also tells the engine its size: nativeResize(a, b, c, d),
   * which computes a / c and b / d (read from libunity), so (surface width, surface
   * height, display width, display height). Without it the engine keeps its default
   * 128x128 screen and draws into the corner. */
  do_resize();
  do_resume();
  debugPrintf("[boot] entering the frame loop\n");
  log_flush_ring();

  uint64_t frames = 0;
  int launch_done = 0;
  unsigned long quiet_at = 0;
  while (!g_dcr_quit_requested && appletMainLoop()) {
    rt_applet_poll(); /* focus: port_focus_lost / port_focus_gained */
    if (!rt_focused()) {
      svcSleepThread(50000000ll);
      continue;
    }
    dcr_input_frame();
    if (g_resize_pending) {
      g_resize_pending = 0;
      do_resize();
    }
    if (g_audio_restart) {
      g_audio_restart = 0;
      debugPrintf("[audio] UnityPlayer.restartFMODAudioDevice\n");
      dcr_audio_fmod_stop();
      dcr_audio_fmod_start(jni_singleton("org/fmod/FMODAudioDevice"));
    }
    jni_looper_run_engine(); /* what the engine posted to its own looper */
    dcr_boost_poll();
    jboolean alive = U.render(g_jni_env, g_thiz);
    frames++;
    g_frames_done = frames;

    unsigned long presented = (unsigned long)dcr_gl_frames();
    if (!launch_done && presented > 0) {
      launch_done = 1;
      dcr_boost_launch_end();
      debugPrintf("[boot] first frame presented (frame %llu)\n", (unsigned long long)frames);
      quiet_at = presented + 180;
    }
    /* From ~3 s after the first picture the log goes to a RAM ring (util.c),
     * written out every 300 frames and on HOME / exit / crash. */
    if (quiet_at && presented >= quiet_at) {
      quiet_at = 0;
      log_set_quiet(1);
    }
    if (frames <= 3 || frames % 600 == 0)
      report(frames);
    if (frames % 300 == 0)
      log_flush_ring();
    if (!alive && frames > 1) {
      debugPrintf("[boot] nativeRender reported the player finished\n");
      break;
    }
  }
  debugPrintf("[boot] leaving the frame loop after %llu frames\n", (unsigned long long)frames);
  log_set_quiet(0);
  log_flush_ring();
  rt_applet_stop();
  exit_guard_start();
  do_pause();
  if (U.done)
    U.done(g_jni_env, g_thiz);
  /* The pause screen's Quit: the game has ended and saved, so the title is
   * started again from the beginning rather than the app closing
   * (port_exit_restart, above: also the way the engine's own _exit goes).
   * Returning from main lets libnx end the process the rest of the way. */
  if (!port_exit_restart()) {
    debugPrintf("[boot] the game has closed\n");
    log_flush_ring();
  }
  return 0;
}
