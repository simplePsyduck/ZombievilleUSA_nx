/* zv1.h -- what Zombieville USA's files share. MIT. */
#ifndef ZV1_H
#define ZV1_H
#include <stddef.h>
#include <stdint.h>

#include "jni.h"
#include "so_util.h"

extern so_module main_mod, unity_mod, mono_mod;

/* zv1_loader.c: libmono, libmain, libunity */
int zv1_load_modules(void);
void zv1_run_constructors(void);

/* zv1_boot.c: UnityPlayer's part, and the frame loop */
int zv1_boot_run(void);

/* mono_rt.c */
int dcr_mono_install(void);
void dcr_mono_hook_exceptions(void);
void dcr_mono_report(void);
#endif
