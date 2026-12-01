/* config.h -- Zombieville USA's own constants. The runtime's settings are in
 * port_config.h (runtime/source/rt_settings.h). MIT.
 *
 * The game: com.MikaMobile.ZombievilleUSA 1.6.1, Unity 4.7.2f1 with Mono,
 * armeabi-v7a. The APK declares UnityPlayerNativeActivity (libmain.so is Unity 4's
 * NativeActivity glue); libunity registers the Java-side natives on
 * com/unity3d/player/UnityPlayer with RegisterNatives in JNI_OnLoad, which this
 * port drives (zv1_boot.c), and reads its data from the APK itself. No plugins:
 * the game's scripts P/Invoke no native library. */
#ifndef ZV1_CONFIG_H
#define ZV1_CONFIG_H
#include "rt_settings.h"

/* the names the files taken from the Crossy Road port use (DCR_*) */
#define DCR_LIB_MAIN    "libmain.so"
#define DCR_LIB_UNITY   "libunity.so"
#define DCR_LIB_MONO    "libmono.so"
#define DCR_DATA_DIR    "assets/bin/Data"
#define DCR_MANAGED_DIR "assets/bin/Data/Managed"
#define DCR_PKG_NAME    PORT_PACKAGE

#define ZV1_ACTIVITY "com/unity3d/player/UnityPlayerNativeActivity"
#define ZV1_PLAYER   "com/unity3d/player/UnityPlayer"
#define ZV1_LIB_MAIN  DCR_LIB_MAIN
#define ZV1_LIB_UNITY DCR_LIB_UNITY
#define ZV1_LIB_MONO  DCR_LIB_MONO
#endif
