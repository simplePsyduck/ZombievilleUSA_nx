/* zv1_track.c -- where the player character is on the screen.
 *
 * The game's controls are on-screen buttons, which dcr_input.c presses by
 * touch, and every one of those has a fixed place. The player character does
 * not: it walks, and it is not even in the same place on the screen from one
 * moment to the next -- standing still, facing the other way, or walking into
 * the end of a level while the camera stops all put him somewhere else. So
 * this asks the game itself, through its own Mono runtime (libmono exports the
 * embedding API -- it is what the game's managed code runs on).
 *
 * FINDING HIM. There is no object called "Player" in this game: the character
 * is the scene object the chosen skin is named after ("hick" for the default
 * one, "ninja", "clown", "gore", "cop", "doctor", "worker"), a root with a
 * Playercontrol script, and only that script is on the real character (the
 * character-select models are the same rigs without it). So the object is
 * taken as the first of
 *   [buttons] player_object   what the player wrote there (a name)
 *   "hick" ... "worker"       the names the game's scene gives the character
 * that carries Playercontrol. Should a build name or tag it differently, the
 * two objects the game itself keeps a reference on are tried as well, by the
 * names their own scene gives them:
 *   "AIHelper"     AIcontrol.playerScript / playerTransform
 *   "Menu Camera"  TitleScreenManager.playerScript / playerObject
 * (those names, and "Uberroot"/"head" below, come from the scene file; they
 * are the game's interface, like its class and field names -- no game code.)
 *
 * HIS PLACE ON SCREEN, best first:
 *   the box      Playercontrol.myAnimation (UnityEngine.Animation)
 *                .localBounds: the box the animation covers, whose top is the
 *                top of what is drawn and whose centre is the middle of it,
 *                whichever way he faces. Lifted into the world by the
 *                animation's own transform (the box is in its space) and
 *                projected by the game's camera. NOTE: this build of
 *                UnityEngine has no Renderer.bounds and no Collider.bounds at
 *                all (Unity's stripper removed them: the game never calls
 *                them), which is why the animation's own bounds are used.
 *   his head     the rig's "head" under "Uberroot", plus PLAYER_HEAD_LIFT
 *                (the head's pivot sits at his neck: 0.79 of the way up a
 *                1.2-unit body, so the top of his head is about 0.4 units
 *                above it). The rig moves that transform as it animates, so
 *                the tap follows the animation and the facing too.
 *   his feet     the transform alone, raised PLAYER_TOP_FRACTION of the
 *                screen: where a sprite is hung from, the transform is at the
 *                feet, so projecting it alone puts the tap far too low.
 * [buttons] player_offset (a fraction of the screen, y positive = down) is
 * added on top, for the last few pixels.
 *
 * THE CAMERA is Playercontrol.cameraCamera; the game's cameras are not tagged
 * MainCamera (Camera.main answers null), so failing that the "Main Camera"
 * object is asked for its Camera.
 *
 * A DOOR OR A VEHICLE HE CAN ENTER. The game takes a touch by casting a ray
 * from the camera through the finger and acting on the collider it hits
 * (Playercontrol.Update: Physics.Raycast(inputRay, inputHit, 100,
 * controlMask)); that is how its on-screen buttons work, and also how a
 * house's door and a vehicle are entered. It lets him in only when he is close
 * enough: Vector3.Distance(myTransform.position, door.position) < 1.5 for a
 * house (door being the house's DoorMarker child) and < 1.8 for a vehicle,
 * and not during the level-clear exit sequence. The port reads the game's own
 * list of the level's houses (Playercontrol's masterHouseList, which
 * generateLevel fills as it spawns them; index 6 is the level's vehicle) and,
 * when he is within the same reach, puts the tap in the middle of that doorway
 * or vehicle -- a point the game's touch ray takes, so the up button opens the
 * door or gets him in. Outside that reach the tap stays on his head, which is
 * the old centred touch. While the game says he is inside, the input lets go of
 * the touch: any held touch that hits a control is read as "leave the house",
 * which would play the door a second time.
 *
 * Only names are used: class, field, property and method names of the game's
 * interface, like the native-method table in NOTES.md -- no game code and no
 * game data. The classes are found by trying them in each of the assemblies
 * the runtime has loaded, not by the assemblies' file names: those are the
 * build's business ("UnityEngine.dll" in one, "UnityEngine" in another). Every
 * step is checked, the step that is missing is logged once, and the tap falls
 * back to [buttons] player_pos. What was found is rooted with a GC handle (so
 * a collection cannot take it away between the lookup and the reads) and
 * looked up again every ten seconds: a destroyed object would answer zeroes,
 * not a crash, but its successor may be another object.
 *
 * A frame that cannot read the character (the level is changing, the game is
 * between scenes) reuses the last place that worked for a moment, so the touch
 * stays on him instead of jumping to the fixed [buttons] player_pos.
 *
 * This runs only while the tap button is held, so a game without the button
 * assigned pays nothing. MIT.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dcr_config.h"
#include "rt_window.h"
#include "so_util.h"
#include "util.h"
#include "zv1.h"
#include "zv1_track.h"

/* Mono's types, opaque: only pointers to them are ever passed around. */
typedef struct MonoDomain MonoDomain;
typedef struct MonoImage MonoImage;
typedef struct MonoAssembly MonoAssembly;
typedef struct MonoClass MonoClass;
typedef struct MonoClassField MonoClassField;
typedef struct MonoMethod MonoMethod;
typedef struct MonoMethodSignature MonoMethodSignature;
typedef struct MonoProperty MonoProperty;
typedef struct MonoObject MonoObject;
typedef struct MonoArray MonoArray;
typedef struct MonoType MonoType;

/* The embedding API, as libmono.so exports it (Mono 2.6, the game's own). */
static MonoDomain *(*p_domain_get)(void);
static void *(*p_thread_attach)(MonoDomain *domain);
static void (*p_assembly_foreach)(void (*fn)(MonoAssembly *, void *), void *user);
static MonoImage *(*p_assembly_get_image)(MonoAssembly *assembly);
static const char *(*p_image_get_name)(MonoImage *image);
static MonoClass *(*p_class_from_name)(MonoImage *image, const char *name_space, const char *name);
static MonoType *(*p_class_get_type)(MonoClass *klass);
static MonoClassField *(*p_class_get_field_from_name)(MonoClass *klass, const char *name);
static void (*p_field_get_value)(MonoObject *obj, MonoClassField *field, void *value);
static MonoProperty *(*p_class_get_property_from_name)(MonoClass *klass, const char *name);
static MonoMethod *(*p_property_get_get_method)(MonoProperty *prop);
static MonoMethod *(*p_class_get_method_from_name)(MonoClass *klass, const char *name, int nparams);
static MonoMethod *(*p_class_get_methods)(MonoClass *klass, void **iter);
static const char *(*p_method_get_name)(MonoMethod *method);
static MonoMethodSignature *(*p_method_signature)(MonoMethod *method);
static uint32_t (*p_signature_get_param_count)(MonoMethodSignature *sig);
static MonoType *(*p_signature_get_params)(MonoMethodSignature *sig, void **iter);
static MonoClass *(*p_class_from_mono_type)(MonoType *type);
static const char *(*p_class_get_name)(MonoClass *klass);
static const char *(*p_class_get_namespace)(MonoClass *klass);
static MonoObject *(*p_runtime_invoke)(MonoMethod *method, void *obj, void **params, MonoObject **exc);
static void *(*p_object_unbox)(MonoObject *obj);
static char *(*p_array_addr)(MonoArray *array, int size, uintptr_t index);
static MonoObject *(*p_string_new)(MonoDomain *domain, const char *text);
static MonoObject *(*p_type_get_object)(MonoDomain *domain, MonoType *type);
static uint32_t (*p_gchandle_new)(MonoObject *obj, int pinned);
static void (*p_gchandle_free)(uint32_t handle);
static MonoDomain *(*p_root_domain)(void);

/* How often (frames) a missing runtime or object is looked at again, how long
 * a found character is trusted before it is looked up again, and how many
 * failed reads in a row keep the last place that worked. */
#define TRACK_RETRY_FRAMES 30
#define TRACK_RELOOK_FRAMES 600
#define TRACK_HOLD_FRAMES 30

/* The most assemblies looked through (the game loads fewer; the runtime's own
 * are in the list too). */
#define TRACK_MAX_IMAGES 48

/* A failure worth one line in debug.log, once per place that reports it: which
 * step could not be read is what says why the tap is on [buttons] player_pos. */
#define TRACK_NOTE(msg)                  \
  do {                                   \
    static int once_;                    \
    if (!once_++)                        \
      debugPrintf("[track] " msg "\n");  \
  } while (0)

/* The character stands about a third of a 720 line screen tall: how far above
 * his transform the tap goes when nothing better can be read. */
#define PLAYER_TOP_FRACTION 0.35f

/* The head's pivot is at his neck (0.786 of a body that is about 1.19 units
 * tall), so his crown is roughly this far above it, in world units -- which
 * the camera turns into the same distance on screen at any zoom. */
#define PLAYER_HEAD_LIFT 0.40f

/* The title screen's main menu, top to bottom as the buttons stand in the
 * scene: the object the game's touch ray has to hit, and the glow it switches
 * on for that button (TitleScreenManager.buttonLightA..D). The names are the
 * scene's own, like "Menu Camera" and the skins below. */
static const struct {
  const char *button;
  const char *light;
} k_menu_items[] = {
    {"newGameButton", "buttonLightA"},
    {"resumeButton", "buttonLightB"},
    {"optionsButton", "buttonLightD"},
    {"howToPlay", "buttonLightC"},
};
#define MENU_ITEMS ((int)(sizeof k_menu_items / sizeof k_menu_items[0]))


/* What was found: the character's own script (the fields the game moves), a
 * transform, or the object that script is on. */
enum { P_NONE, P_SCRIPT, P_TRANSFORM, P_GO };

/* What the last place was worked out from. */
enum { ANCHOR_NONE, ANCHOR_BOX, ANCHOR_HEAD, ANCHOR_RAISE };

static const char *const k_anchor_text[] = {
    "", "the box its animation draws", "the head of its rig",
    "its own place, raised a character's height"};

static struct {
  int api_ok, giveup, classes_ok;
  int retry_look; /* frames to wait before looking the character up again */
  MonoDomain *domain;
  MonoImage *images[TRACK_MAX_IMAGES]; /* every loaded assembly's image */
  const char *image_names[TRACK_MAX_IMAGES];
  int nimages;
  MonoImage *script_img;
  MonoClass *go_class, *transform_class, *animation_class, *camera_class, *component_class;
  MonoClass *collider_class; /* the menu buttons': the middle of one is the tap */
  MonoClass *player_class, *ai_class, *title_class;
  MonoClassField *f_my_transform, *f_my_animation, *f_my_camera;
  MonoClassField *f_ai_script, *f_ai_transform;
  MonoClassField *f_title_object, *f_title_script;
  MonoClassField *f_title_timer, *f_title_list; /* the character select on the title screen */
  MonoMethod *m_find, *m_go_transform, *m_get_transform, *m_get_animation, *m_get_component;
  MonoMethod *m_go_active; /* GameObject.set_active(bool): a button's glow */
  MonoMethod *m_array_length; /* System.Array.get_Length */
  MonoMethod *m_position, *m_find_child, *m_transform_point, *m_local_bounds;
  MonoMethod *m_world_to_viewport, *m_camera_main;
  MonoMethod *m_get_go, *m_get_bounds; /* Component.gameObject, Collider.bounds */
  MonoObject *player_type, *ai_type, *title_type, *camera_type, *collider_type;
  int kind;        /* P_*: what g.obj is */
  MonoObject *obj; /* the character, rooted by g.handle */
  uint32_t handle;
  int age;
  MonoObject *camera; /* found by name when the script has none */
  uint32_t camera_handle;
  int camera_age;
  MonoObject *title; /* the title screen's script, on the "Menu Camera" object */
  uint32_t title_handle;
  int title_age, title_retry; /* when it is looked up again */
  MonoObject *menu_camera; /* the camera that draws the title screen */
  uint32_t menu_camera_handle;
  int menu_camera_age;
  MonoClassField *f_menu_light[MENU_ITEMS]; /* the glow of each main-menu button */
  MonoClassField *f_paused; /* Playercontrol.paused: the pause screen */
  int nav_screen; /* NAV_*: which of the game's menus was up on the last look */
  int nav_sel;    /* the chosen button of that screen, an index into its table */
  MonoClassField *f_exit_sequence; /* the level-clear exit: doors are shut then */
  MonoClassField *f_house_list; /* masterHouseList: the level's houses, and its vehicle */
  MonoClassField *f_indoors, *f_driving; /* already inside a house or a vehicle */
  int inside;   /* the game says he is indoors or in a vehicle */
  int exit_seq; /* the level-clear exit is running */
  float obj_x, obj_y, obj_z; /* the middle of the door/vehicle he can enter */
  int obj_ok;                /* obj_x/y/z are worth using */
  int obj_was, obj_logs;
  char obj_name[48];         /* what the last one was, for debug.log */
  float last_x, last_y; /* the last place read from the game */
  int last_ok;          /* 1: last_x/last_y are worth reusing */
  int last_misses;      /* reads that have failed since then */
  int last_anchor;      /* ANCHOR_*: what the last place came from */
  int call_failed;      /* the last managed call raised */
  int logged_exception;
} g;

static int bind_api(void) {
  if (g.api_ok)
    return 1;
  if (g.giveup)
    return 0;
#define SYM(var, name)                                                     \
  do {                                                                     \
    var = (typeof(var))so_try_find_addr_rx(&mono_mod, name);                \
    if (!var) {                                                            \
      debugPrintf("[track] libmono has no %s: the tracked tap is off "      \
                  "([gamepad] tap_player still uses [buttons] player_pos)\n", \
                  name);                                                   \
      g.giveup = 1;                                                        \
      return 0;                                                            \
    }                                                                      \
  } while (0)
  SYM(p_domain_get, "mono_domain_get");
  SYM(p_thread_attach, "mono_thread_attach");
  p_root_domain = (typeof(p_root_domain))so_try_find_addr_rx(&mono_mod, "mono_get_root_domain");
  SYM(p_assembly_foreach, "mono_assembly_foreach");
  SYM(p_assembly_get_image, "mono_assembly_get_image");
  SYM(p_image_get_name, "mono_image_get_name");
  SYM(p_class_from_name, "mono_class_from_name");
  SYM(p_class_get_type, "mono_class_get_type");
  SYM(p_class_get_field_from_name, "mono_class_get_field_from_name");
  SYM(p_field_get_value, "mono_field_get_value");
  /* Element access only feeds the door lookup from the game's own house list;
   * the name fallback does without it, so a libmono without it must not turn
   * the whole tracked tap off. (This Mono does not export mono_array_length:
   * System.Array.get_Length answers the length instead.) */
  p_array_addr = (typeof(p_array_addr))so_try_find_addr_rx(&mono_mod, "mono_array_addr_with_size");
  if (!p_array_addr)
    debugPrintf("[track] libmono has no mono_array_addr_with_size: the houses are found by name only\n");
  SYM(p_class_get_property_from_name, "mono_class_get_property_from_name");
  SYM(p_property_get_get_method, "mono_property_get_get_method");
  SYM(p_class_get_method_from_name, "mono_class_get_method_from_name");
  SYM(p_class_get_methods, "mono_class_get_methods");
  SYM(p_method_get_name, "mono_method_get_name");
  SYM(p_method_signature, "mono_method_signature");
  SYM(p_signature_get_param_count, "mono_signature_get_param_count");
  SYM(p_signature_get_params, "mono_signature_get_params");
  SYM(p_class_from_mono_type, "mono_class_from_mono_type");
  SYM(p_class_get_name, "mono_class_get_name");
  SYM(p_class_get_namespace, "mono_class_get_namespace");
  SYM(p_runtime_invoke, "mono_runtime_invoke");
  SYM(p_object_unbox, "mono_object_unbox");
  SYM(p_string_new, "mono_string_new");
  SYM(p_type_get_object, "mono_type_get_object");
  SYM(p_gchandle_new, "mono_gchandle_new");
  SYM(p_gchandle_free, "mono_gchandle_free");
#undef SYM
  g.api_ok = 1;
  return 1;
}

/* ------------------------------------------------------------------ images */
/* Every assembly the runtime has loaded, by image. Which one has which class
 * is worked out below, by asking each for the class. */
static void foreach_assembly(MonoAssembly *assembly, void *user) {
  (void)user;
  if (g.nimages >= TRACK_MAX_IMAGES)
    return;
  MonoImage *image = p_assembly_get_image(assembly);
  if (!image)
    return;
  g.images[g.nimages] = image;
  g.image_names[g.nimages] = p_image_get_name(image);
  g.nimages++;
}

/* `name` in `image`, in the global namespace: Mono spells one as "" or NULL
 * depending on where the name came from, so both are tried. */
static MonoClass *class_in(MonoImage *image, const char *name_space, const char *name) {
  MonoClass *klass = p_class_from_name(image, name_space, name);
  if (!klass && name_space && !name_space[0])
    klass = p_class_from_name(image, NULL, name);
  return klass;
}

/* The class, in the assembly whose name contains `hint` first (that is the one
 * it is in, so the usual answer is quick), then in every assembly: the file
 * names differ between builds, the class names do not. `from` gets the image
 * the class was found in, for the log. */
static MonoClass *class_from(const char *hint, const char *name_space, const char *name,
                             MonoImage **from) {
  for (int pass = 0; pass < (hint ? 2 : 1); pass++) {
    for (int i = 0; i < g.nimages; i++) {
      if (pass == 0 && (!g.image_names[i] || !strstr(g.image_names[i], hint)))
        continue;
      MonoClass *klass = class_in(g.images[i], name_space, name);
      if (klass) {
        if (from)
          *from = g.images[i];
        return klass;
      }
    }
  }
  return NULL;
}

static MonoMethod *getter(MonoClass *klass, const char *name) {
  MonoProperty *prop = klass ? p_class_get_property_from_name(klass, name) : NULL;
  return prop ? p_property_get_get_method(prop) : NULL;
}

static MonoMethod *method(MonoClass *klass, const char *name, int nparams) {
  return klass ? p_class_get_method_from_name(klass, name, nparams) : NULL;
}

/* `name` on `klass` whose one parameter is a System.Type. GetComponent has a
 * one-parameter overload for a Type and another for a string, and which one
 * mono_class_get_method_from_name() answers first is not worth guessing: a
 * Type passed to the string overload would throw at once. */
static MonoMethod *method_type_param(MonoClass *klass, const char *name) {
  if (!klass || !p_class_get_methods)
    return NULL;
  void *iter = NULL;
  MonoMethod *m;
  while ((m = p_class_get_methods(klass, &iter)) != NULL) {
    if (strcmp(p_method_get_name(m), name))
      continue;
    MonoMethodSignature *sig = p_method_signature(m);
    if (!sig || p_signature_get_param_count(sig) != 1)
      continue;
    void *piter = NULL;
    MonoType *param = p_signature_get_params(sig, &piter);
    if (!param)
      continue;
    MonoClass *pc = p_class_from_mono_type(param);
    const char *pn = p_class_get_name(pc), *pns = p_class_get_namespace(pc);
    if (pn && !strcmp(pn, "Type") && pns && !strcmp(pns, "System"))
      return m;
  }
  return NULL;
}

/* The game's classes and the members this reads. 0 while they are not there
 * yet (Mono starts after the first frames; scripts load after that). */
static int bind_classes(void) {
  if (g.classes_ok)
    return 1;
  if (g.giveup)
    return 0;
  if (!bind_api())
    return 0;
  if (!g.domain) {
    /* mono_domain_get() answers only on a thread Mono knows; if this frame
     * loop's thread has not entered managed code itself, attach it to the root
     * domain (a no-op if it is already attached) and ask again. */
    MonoDomain *root = p_root_domain ? p_root_domain() : NULL;
    if (!root)
      return 0; /* Mono is not up yet */
    g.domain = p_domain_get();
    if (!g.domain) {
      p_thread_attach(root); /* this thread has not entered managed code itself */
      g.domain = p_domain_get();
    }
    if (!g.domain)
      return 0;
  }
  g.nimages = 0;
  p_assembly_foreach(foreach_assembly, NULL);
  if (!g.nimages) {
    TRACK_NOTE("the game's assemblies are not loaded yet (still waiting)");
    return 0;
  }

  {
    /* The length of the game's Transform[] house list. This Mono has no
     * mono_array_length export, and get_Length is the managed way to ask. */
    MonoClass *array_class = class_from("mscorlib", "System", "Array", NULL);
    g.m_array_length = getter(array_class, "Length");
  }
  g.go_class = class_from("UnityEngine", "UnityEngine", "GameObject", NULL);
  g.transform_class = class_from("UnityEngine", "UnityEngine", "Transform", NULL);
  g.animation_class = class_from("UnityEngine", "UnityEngine", "Animation", NULL);
  g.camera_class = class_from("UnityEngine", "UnityEngine", "Camera", NULL);
  g.component_class = class_from("UnityEngine", "UnityEngine", "Component", NULL);
  g.collider_class = class_from("UnityEngine", "UnityEngine", "Collider", NULL);
  if (!g.go_class || !g.transform_class || !g.camera_class) {
    TRACK_NOTE("the UnityEngine classes (GameObject / Transform / Camera) are not loaded yet");
    return 0;
  }

  g.m_find = method(g.go_class, "Find", 1);
  g.m_go_transform = method(g.go_class, "get_transform", 0);
  g.m_go_active = method(g.go_class, "set_active", 1);
  g.m_get_transform = method(g.component_class, "get_transform", 0);
  g.m_get_animation = method(g.component_class, "get_animation", 0);
  g.m_get_component = method_type_param(g.go_class, "GetComponent");
  if (!g.m_get_component)
    g.m_get_component = method(g.go_class, "GetComponent", 1);
  g.m_position = getter(g.transform_class, "position");
  g.m_find_child = method(g.transform_class, "Find", 1);
  g.m_transform_point = method(g.transform_class, "TransformPoint", 1);
  g.m_local_bounds = getter(g.animation_class, "localBounds");
  g.m_world_to_viewport = method(g.camera_class, "WorldToViewportPoint", 1);
  g.m_camera_main = getter(g.camera_class, "main");
  g.m_get_go = getter(g.component_class, "gameObject");
  g.m_get_bounds = getter(g.collider_class, "bounds");
  if (!g.m_find || !g.m_go_transform || !g.m_position || !g.m_world_to_viewport) {
    TRACK_NOTE("the methods it needs (GameObject.Find / Transform.position / WorldToViewportPoint)");
    return 0;
  }

  /* The game's script assembly. Without Playercontrol the character cannot be
   * told from the character-select models of the same rig, and the two
   * references below are the fallback. */
  g.player_class = class_from("Assembly-UnityScript", "", "Playercontrol", &g.script_img);
  g.ai_class = class_from("Assembly-UnityScript", "", "AIcontrol", NULL);
  g.title_class = class_from("Assembly-UnityScript", "", "TitleScreenManager", NULL);
  if (!g.player_class) {
    /* The assemblies the runtime actually has, so the log says what to look
     * in rather than just that it was not found. */
    static int listed;
    if (!listed++) {
      debugPrintf("[track] %d assemblies, no Playercontrol:", g.nimages);
      for (int i = 0; i < g.nimages && i < 12; i++)
        debugPrintf(" %s", g.image_names[i] ? g.image_names[i] : "?");
      debugPrintf("\n");
    }
    TRACK_NOTE("no Playercontrol script in the game's assemblies ([buttons] player_object)");
  } else {
    g.player_type = p_type_get_object(g.domain, p_class_get_type(g.player_class));
    g.f_my_transform = p_class_get_field_from_name(g.player_class, "myTransform");
    g.f_my_animation = p_class_get_field_from_name(g.player_class, "myAnimation");
    g.f_my_camera = p_class_get_field_from_name(g.player_class, "cameraCamera");
    g.f_exit_sequence = p_class_get_field_from_name(g.player_class, "exitSequence");
    g.f_house_list = p_class_get_field_from_name(g.player_class, "masterHouseList");
    g.f_indoors = p_class_get_field_from_name(g.player_class, "indoors");
    g.f_driving = p_class_get_field_from_name(g.player_class, "driving");
    g.f_paused = p_class_get_field_from_name(g.player_class, "paused");
    debugPrintf("[track] the character's script is Playercontrol, in %s\n",
                g.script_img && p_image_get_name(g.script_img) ? p_image_get_name(g.script_img) : "?");
    if (!g.f_house_list || !g.f_indoors || !g.f_driving)
      debugPrintf("[track] door fields: masterHouseList %s, indoors %s, driving %s\n",
                  g.f_house_list ? "found" : "MISSING", g.f_indoors ? "found" : "MISSING",
                  g.f_driving ? "found" : "MISSING");
  }
  if (g.ai_class) {
    g.ai_type = p_type_get_object(g.domain, p_class_get_type(g.ai_class));
    g.f_ai_script = p_class_get_field_from_name(g.ai_class, "playerScript");
    g.f_ai_transform = p_class_get_field_from_name(g.ai_class, "playerTransform");
  }
  if (g.title_class) {
    g.title_type = p_type_get_object(g.domain, p_class_get_type(g.title_class));
    g.f_title_script = p_class_get_field_from_name(g.title_class, "playerScript");
    g.f_title_object = p_class_get_field_from_name(g.title_class, "playerObject");
    g.f_title_timer = p_class_get_field_from_name(g.title_class, "timer");
    g.f_title_list = p_class_get_field_from_name(g.title_class, "CSTransforms");
    for (int i = 0; i < MENU_ITEMS; i++)
      g.f_menu_light[i] = p_class_get_field_from_name(g.title_class, k_menu_items[i].light);
    if (!g.f_title_timer || !g.f_title_list)
      debugPrintf("[track] the character select: TitleScreenManager.timer %s, CSTransforms %s\n",
                  g.f_title_timer ? "found" : "MISSING", g.f_title_list ? "found" : "MISSING");
    if (!g.m_go_active)
      debugPrintf("[track] the main menu: GameObject.set_active is missing, so nothing marks "
                  "the chosen button\n");
  }
  g.camera_type = p_type_get_object(g.domain, p_class_get_type(g.camera_class));
  if (g.collider_class)
    g.collider_type = p_type_get_object(g.domain, p_class_get_type(g.collider_class));

  g.classes_ok = 1;
  return 1;
}

/* ------------------------------------------------------------------ object */
static void drop_player(void) {
  if (g.handle) {
    p_gchandle_free(g.handle);
    g.handle = 0;
  }
  g.obj = NULL;
  g.kind = P_NONE;
  g.age = 0;
  g.obj_ok = 0; /* the door the old character could enter is not his */
  g.obj_was = 0;
  g.obj_name[0] = 0;
}

void zv1_track_reset(void) {
  drop_player();
  g.last_ok = 0;
  g.last_misses = 0;
  g.obj_ok = 0;
  g.obj_was = 0;
  g.obj_name[0] = 0;
}

static MonoObject *invoke(MonoMethod *method_, void *obj, void **params) {
  MonoObject *exc = NULL;
  MonoObject *ret = p_runtime_invoke(method_, obj, params, &exc);
  g.call_failed = exc != NULL;
  if (exc) {
    if (g.logged_exception++ < 3)
      debugPrintf("[track] the game raised an exception in a managed call (is the character gone?)\n");
    return NULL;
  }
  return ret;
}

/* A getter whose value is a struct: Mono boxes it, and unboxing gives its
 * address. */
static int invoke_struct(MonoMethod *method_, MonoObject *obj, void *dst, size_t bytes) {
  MonoObject *boxed = invoke(method_, obj, NULL);
  if (!boxed)
    return 0;
  const void *value = p_object_unbox(boxed);
  if (!value)
    return 0;
  memcpy(dst, value, bytes);
  return 1;
}

/* GameObject.Find: the active object with this name (or this tag's first). */
static MonoObject *find_named(const char *name) {
  if (!g.m_find || !name || !name[0])
    return NULL;
  MonoObject *text = p_string_new(g.domain, name);
  if (!text)
    return NULL;
  void *args[1] = {text};
  return invoke(g.m_find, NULL, args);
}

/* GameObject.GetComponent(Type). */
static MonoObject *component_of(MonoObject *go, MonoObject *type) {
  if (!go || !type || !g.m_get_component)
    return NULL;
  void *args[1] = {type};
  return invoke(g.m_get_component, go, args);
}

static MonoObject *child_of(MonoObject *transform, const char *name) {
  if (!transform || !g.m_find_child)
    return NULL;
  MonoObject *text = p_string_new(g.domain, name);
  if (!text)
    return NULL;
  void *args[1] = {text};
  return invoke(g.m_find_child, transform, args);
}

/* Remember what the tap reads from, and say so once (a character that is
 * still the same object is not reported again: it is looked up afresh only to
 * see whether it is still there). */
static int take(int kind, MonoObject *obj, const char *how) {
  if (!obj)
    return 0;
  g.retry_look = 0;
  g.age = 0;
  if (g.kind == kind && g.obj == obj)
    return 1;
  drop_player();
  g.kind = kind;
  g.obj = obj;
  g.handle = p_gchandle_new(obj, 0);
  g.last_ok = 0; /* a new character: the old place is not his */
  if (how)
    debugPrintf("[track] the player character: %s\n", how);
  return 1;
}

/* A GameObject, if the character's script is on it: the character-select
 * models carry the same rig and are named after their skin too, so only the
 * object running Playercontrol is taken (unless the script could not be
 * found at all, and then the name is all there is to go on). */
static int take_go(MonoObject *go, const char *name) {
  g.call_failed = 0;
  MonoObject *script = component_of(go, g.player_type);
  if (!script && g.call_failed)
    return take(P_GO, go, "the game object the lookup found (GetComponent failed)");
  if (!script && g.m_get_component && g.player_type)
    return 0; /* a rig without the script: not the character */
  char how[128];
  if (name)
    snprintf(how, sizeof how, "the game object \"%s\"%s", name,
             script ? ", through its Playercontrol script" : "");
  else
    snprintf(how, sizeof how, "the object the game's own title screen starts");
  return take(script ? P_SCRIPT : P_GO, script ? script : go, how);
}

static int locate(void) {
  if (g.kind != P_NONE) {
    if (++g.age < TRACK_RELOOK_FRAMES)
      return 1;
    g.age = 0; /* time to look again: a level change may replace the object */
  }
  if (g.retry_look > 0) {
    g.retry_look--;
    return g.kind != P_NONE; /* what is held still stands */
  }
  g.retry_look = TRACK_RETRY_FRAMES;
  const DcrConfig *c = dcr_config();

  /* What [buttons] player_object says (a tag or a name), then the names the
   * game's own scene gives the character. */
  if (c->player_object[0]) {
    MonoObject *go = find_named(c->player_object);
    if (go && take_go(go, c->player_object))
      return 1;
  }
  static const char *const k_names[] = {"hick", "ninja", "clown", "gore",
                                        "cop",  "doctor", "worker"};
  for (unsigned i = 0; i < sizeof k_names / sizeof k_names[0]; i++) {
    if (c->player_object[0] && !strcmp(k_names[i], c->player_object))
      continue;
    MonoObject *go = find_named(k_names[i]);
    if (go && take_go(go, k_names[i]))
      return 1;
  }

  /* The two objects the game keeps a reference to the character on. */
  if (g.ai_type && g.f_ai_script) {
    MonoObject *comp = component_of(find_named("AIHelper"), g.ai_type);
    if (comp) {
      MonoObject *script = NULL;
      p_field_get_value(comp, g.f_ai_script, &script);
      if (script)
        return take(P_SCRIPT, script, "the character its AIHelper follows");
      if (g.f_ai_transform) {
        MonoObject *transform = NULL;
        p_field_get_value(comp, g.f_ai_transform, &transform);
        if (transform)
          return take(P_TRANSFORM, transform, "the transform its AIHelper follows");
      }
    }
  }
  if (g.title_type && (g.f_title_object || g.f_title_script)) {
    MonoObject *comp = component_of(find_named("Menu Camera"), g.title_type);
    if (comp) {
      MonoObject *script = NULL;
      if (g.f_title_script)
        p_field_get_value(comp, g.f_title_script, &script);
      if (script)
        return take(P_SCRIPT, script, "the character the title screen starts");
      if (g.f_title_object) {
        MonoObject *go = NULL;
        p_field_get_value(comp, g.f_title_object, &go);
        if (go && take_go(go, NULL))
          return 1;
      }
    }
  }
  TRACK_NOTE("no player object in the game's scene yet (still loading?); "
             "the tap uses [buttons] player_pos");
  return g.kind != P_NONE;
}

/* ------------------------------------------------------------------ place */
/* Not NaN and within anything the game could mean. (Called `sane`, not
 * `finite`: the latter is a C99 built-in, and gcc rightly warns when a static
 * function shadows it with a float parameter.) */
static int sane(float v) { return v == v && v > -1.0e9f && v < 1.0e9f; }

/* The character: the script's own transform field (that is the one the game
 * moves), else the transform of the object the script or object is on. */
static int player_transform(MonoObject **out, MonoObject **script) {
  MonoObject *transform = NULL;
  *script = g.kind == P_SCRIPT ? g.obj : NULL;
  if (g.kind == P_SCRIPT) {
    if (g.f_my_transform)
      p_field_get_value(g.obj, g.f_my_transform, &transform);
    if (!transform && g.m_get_transform)
      transform = invoke(g.m_get_transform, g.obj, NULL);
  } else if (g.kind == P_GO) {
    transform = invoke(g.m_go_transform, g.obj, NULL);
  } else if (g.kind == P_TRANSFORM) {
    transform = g.obj;
  }
  *out = transform;
  return transform != NULL;
}

/* Where the top centre of what is drawn is, in world space: the top of the
 * animation's box, which is the same whichever way the sprite faces and does
 * not care where the sprite's pivot sits. 0 when this build cannot say (an
 * empty box: the game's rigs are separate meshes, and their clips may carry no
 * bounds at all), and the caller aims at the head instead.
 *
 * The box's numbers are in the space of the object the animation is on, so that
 * object's transform is what lifts them into the world. */
static int box_top(MonoObject *animation, float *out) {
  if (!animation || !g.m_local_bounds || !g.m_transform_point)
    return 0;
  float b[6]; /* Bounds: centre xyz, extents xyz */
  if (!invoke_struct(g.m_local_bounds, animation, b, sizeof b))
    return 0;
  if (!sane(b[0]) || !sane(b[1]) || !sane(b[2]) || !sane(b[3]) || !sane(b[4]) || !sane(b[5]))
    return 0;
  if (b[3] <= 0.0f || b[3] > 1000.0f || b[4] <= 0.0f || b[4] > 1000.0f)
    return 0; /* not filled in, or nonsense */
  MonoObject *space = g.m_get_transform ? invoke(g.m_get_transform, animation, NULL) : NULL;
  if (!space)
    return 0;
  float local[3] = {b[0], b[1] + b[4], b[2]}; /* centre x/z, top y */
  void *args[1] = {local};
  MonoObject *boxed = invoke(g.m_transform_point, space, args);
  if (!boxed)
    return 0;
  const float *w = p_object_unbox(boxed);
  if (!w || !sane(w[0]) || !sane(w[1]) || !sane(w[2]))
    return 0;
  out[0] = w[0];
  out[1] = w[1];
  out[2] = w[2];
  return 1;
}

/* The head of the rig the game animates: "Uberroot/head" is the transform the
 * animation turns and lifts as he walks, leans and fires, so following it
 * follows the drawing. The pivot is at his neck, hence PLAYER_HEAD_LIFT for
 * the tap at the top of him. */
static int head_at(MonoObject *transform, float lift, float *out) {
  if (!g.m_position)
    return 0;
  MonoObject *head = child_of(child_of(transform, "Uberroot"), "head");
  if (!head)
    head = child_of(transform, "head");
  if (!head)
    return 0;
  float p[3];
  if (!invoke_struct(g.m_position, head, p, sizeof p))
    return 0;
  if (!sane(p[0]) || !sane(p[1]) || !sane(p[2]))
    return 0;
  out[0] = p[0];
  out[1] = p[1] + lift;
  out[2] = p[2];
  return 1;
}

static int head_point(MonoObject *transform, float *out) {
  return head_at(transform, PLAYER_HEAD_LIFT, out);
}

/* ---------------------------------------------------------------- objects */
/* The length of a managed array (System.Array.get_Length), 0 if it cannot be
 * asked. */
static int array_len(MonoArray *array) {
  if (!array || !g.m_array_length)
    return 0;
  MonoObject *boxed = invoke(g.m_array_length, (MonoObject *)array, NULL);
  const int32_t *n = boxed ? p_object_unbox(boxed) : NULL;
  return n && *n > 0 ? *n : 0;
}

/* Is the door/vehicle lookup possible? It needs the level's house list (the
 * player script's masterHouseList, a Transform[]), a position for each entry,
 * and the camera to put the door on the screen. Without the list, the clone
 * names are looked up with GameObject.Find. */
static int object_scan_ready(void) {
  const int list = g.f_house_list != NULL && g.m_array_length && p_array_addr;
  return g.m_go_transform && g.m_find_child && g.m_position && g.m_world_to_viewport &&
         (list || g.m_find);
}

/* One element of the game's managed reference array. */
static MonoObject *array_ref(MonoArray *array, uintptr_t index) {
  if (!array || !p_array_addr)
    return NULL;
  char *slot = p_array_addr(array, (int)sizeof(void *), index);
  return slot ? *(MonoObject *const *)slot : NULL;
}

/* The game's own "he is inside a house or a vehicle" and "the level is ending"
 * flags. While inside, any touch that hits a control makes the game leave the
 * house (Playercontrol.Update's indoors branch, where a clear doorButton turns
 * indoors off and plays the door again), so the input lets go of the touch
 * then; and no door is looked for. */
static void read_flags(MonoObject *script) {
  g.inside = 0;
  g.exit_seq = 0;
  if (!script)
    return;
  uint8_t v = 0;
  if (g.f_indoors) {
    p_field_get_value(script, g.f_indoors, &v);
    g.inside = v != 0;
  }
  if (!g.inside && g.f_driving) {
    p_field_get_value(script, g.f_driving, &v);
    g.inside = v != 0;
  }
  if (g.f_exit_sequence) {
    v = 0;
    p_field_get_value(script, g.f_exit_sequence, &v);
    g.exit_seq = v != 0;
  }
}

/* The clone names the game's own touch branch acts on, and the reach of its
 * "can he get in" check (Playercontrol.Update: a house when the player is
 * within 1.5 of its DoorMarker, a vehicle within 1.8 of its transform, and
 * not during the level-clear exit sequence). */
static const char *const k_house_names[] = {"House1(Clone)", "House2(Clone)", "House3(Clone)",
                                            "House4(Clone)"};
static const char *const k_vehicle_names[] = {"Ambulance(Clone)", "Helicopter(Clone)",
                                              "snowPlow(Clone)", "sportsCar(Clone)"};
#define OBJ_HOUSE_REACH 1.5f
#define OBJ_VEHICLE_REACH 1.8f

/* How far above the door's marker (at the foot of the door) and above a
 * vehicle's own place (at its feet) the tap goes: the middle of the doorway or
 * of the vehicle, which is where its collider is. */
#define OBJ_MIDDLE_LIFT 0.5f

/* If the character is close enough to enter a house or vehicle, remember that
 * object's middle and put the tap there instead of on his head.
 *
 * The houses come from the game's own list: Playercontrol.masterHouseList, a
 * Transform[] that generateLevel fills with every house it spawns, and whose
 * index 6 holds the level's vehicle. That list is why the tap finds the house
 * he is at: GameObject.Find answers only one object per name, and a level has
 * many House1(Clone) copies. An element with a DoorMarker child is a house;
 * index 6 is the vehicle. Nothing is raycast: the game's own reach check
 * decides, so the tap is on the door only when the game would let him in.
 *
 * If the list cannot be read (before generateLevel, or a different build), the
 * clone names are looked up instead, as the game's touch branch names them. */
static void scan_objects(MonoObject *camera, MonoObject *script, const float *player) {
  if (!object_scan_ready() || !camera) {
    g.obj_ok = 0;
    g.obj_name[0] = 0;
    return;
  }
  /* While he is inside, keep the door he entered: the next press (the way out)
   * then lands on it, and the game leaves the house. The touch of the press
   * that entered is lifted (dcr_input.c), so it does not read it as "leave". */
  if (g.inside)
    return;
  g.obj_ok = 0;
  g.obj_name[0] = 0;
  /* Not while the level is ending: then the game would not let him in. */
  if (g.exit_seq)
    return;

  int vw, vh;
  dcr_window_size(&vw, &vh);
  if (vw <= 0 || vh <= 0)
    return;

  float best = 1.0e30f, target[3] = {0.0f, 0.0f, 0.0f};
  int found = 0, listed = 0;

  MonoArray *list = NULL;
  if (script && g.f_house_list)
    p_field_get_value(script, g.f_house_list, &list);
  if (list && p_array_addr) {
    const uintptr_t n = (uintptr_t)array_len(list);
    listed = n > 0;
    static int logged_list;
    if (listed && !logged_list) {
      logged_list = 1;
      debugPrintf("[track] the level's house list has %u entries\n", (unsigned)n);
    }
    for (uintptr_t i = 0; i < n; i++) {
      MonoObject *transform = array_ref(list, i);
      if (!transform)
        continue;
      MonoObject *marker = child_of(transform, "DoorMarker");
      const int vehicle = marker == NULL && i == 6; /* generateLevel puts the vehicle here */
      if (!marker && !vehicle)
        continue;
      MonoObject *anchor = marker ? marker : transform;
      const float reach = vehicle ? OBJ_VEHICLE_REACH : OBJ_HOUSE_REACH;
      float p[3];
      if (!invoke_struct(g.m_position, anchor, p, sizeof p))
        continue;
      if (!sane(p[0]) || !sane(p[1]) || !sane(p[2]))
        continue;
      const float dx = p[0] - player[0], dy = p[1] - player[1], dz = p[2] - player[2];
      const float d2 = dx * dx + dy * dy + dz * dz;
      if (d2 >= reach * reach || d2 >= best)
        continue;
      best = d2;
      found = 1;
      target[0] = p[0];
      target[1] = p[1] + OBJ_MIDDLE_LIFT;
      target[2] = p[2];
      snprintf(g.obj_name, sizeof g.obj_name, "%s %u", vehicle ? "vehicle" : "house", (unsigned)i);
    }
  }

  /* No list to read: the clone names, one object per name (GameObject.Find). */
  if (!found && !listed) {
    for (int kind = 0; kind < 2; kind++) {
      const char *const *names = kind ? k_vehicle_names : k_house_names;
      const float reach = kind ? OBJ_VEHICLE_REACH : OBJ_HOUSE_REACH;
      for (int i = 0; i < 4; i++) {
        MonoObject *go = find_named(names[i]);
        if (!go)
          continue;
        MonoObject *transform = invoke(g.m_go_transform, go, NULL);
        if (!transform)
          continue;
        MonoObject *anchor = transform;
        if (!kind) {
          /* A house is entered at the door, not at the house's own place (the
           * root is to the side of the doorway). The game itself needs this
           * child: hit.transform.Find("DoorMarker"). */
          anchor = child_of(transform, "DoorMarker");
          if (!anchor)
            continue;
        }
        float p[3];
        if (!invoke_struct(g.m_position, anchor, p, sizeof p))
          continue;
        if (!sane(p[0]) || !sane(p[1]) || !sane(p[2]))
          continue;
        const float dx = p[0] - player[0], dy = p[1] - player[1], dz = p[2] - player[2];
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 >= reach * reach || d2 >= best)
          continue;
        best = d2;
        found = 1;
        target[0] = p[0];
        target[1] = p[1] + OBJ_MIDDLE_LIFT;
        target[2] = p[2];
        snprintf(g.obj_name, sizeof g.obj_name, "%s", names[i]);
      }
    }
  }
  if (!found)
    return;

  void *args[1] = {target};
  MonoObject *boxed = invoke(g.m_world_to_viewport, camera, args);
  const float *vp = boxed ? p_object_unbox(boxed) : NULL;
  if (!vp || !sane(vp[0]) || !sane(vp[1]) || !(vp[2] > 0.0f))
    return;
  const float ox = vp[0] * (float)vw, oy = (1.0f - vp[1]) * (float)vh;
  if (ox < 0.0f || ox > (float)vw - 1.0f || oy < 0.0f || oy > (float)vh - 1.0f)
    return;
  g.obj_x = target[0];
  g.obj_y = target[1];
  g.obj_z = target[2];
  g.obj_ok = 1;
}

/* The camera that draws him: his own script's, else Camera.main, else the
 * object the game calls "Main Camera" (its cameras are not tagged MainCamera,
 * so Camera.main is null in this game). */
static MonoObject *camera_now(MonoObject *script) {
  MonoObject *camera = NULL;
  if (script && g.f_my_camera)
    p_field_get_value(script, g.f_my_camera, &camera);
  if (camera)
    return camera;
  if (g.m_camera_main && (camera = invoke(g.m_camera_main, NULL, NULL)) != NULL)
    return camera;
  if (g.camera && ++g.camera_age < TRACK_RELOOK_FRAMES)
    return g.camera;
  if (g.camera_handle) {
    p_gchandle_free(g.camera_handle);
    g.camera_handle = 0;
    g.camera = NULL;
  }
  camera = component_of(find_named("Main Camera"), g.camera_type);
  if (!camera)
    return NULL;
  g.camera = camera;
  g.camera_handle = p_gchandle_new(camera, 0);
  g.camera_age = 0;
  return camera;
}

/* ------------------------------------------------------ the character select */
/* The title screen's character select -- what "New Game" opens -- is the one
 * menu that no button drives: TitleScreenManager (in state 21, its `timer`)
 * raycasts the first touch and acts on the TAG of the model it hits, "0" to
 * "6", so a finger on a character is the only way to choose one; there are no
 * arrows, and nothing in the game's assembly reads a key or an axis there. So
 * the port does what a finger does: a tap on the character next to the chosen
 * one. The seven models are the game's own CSTransforms array, which it lifts
 * onto its bar when the screen opens, and it nudges the chosen one 0.05
 * forward in z -- which is how the chosen one is told from the rest without a
 * table of skins. The tap goes to that model's "Uberroot/head", which is inside
 * the collider the game's ray hits. Nothing here runs unless that screen is
 * up, so left/right still walk everywhere else. */
#define CHARSEL_STATE 21.0f
#define CHARSEL_MAX 16
#define CHARSEL_RETRY 120 /* frames between looks for the title screen */

/* The title screen's own script, on the object the game calls "Menu Camera"
 * (the same object the player lookup already asks for its playerScript). It
 * is only there on the title screen; looked up again now and then, because a
 * destroyed object answers zeroes rather than crashing. */
static MonoObject *title_now(void) {
  if (!g.title_class || !g.f_title_timer || !g.f_title_list)
    return NULL;
  if (g.title && ++g.title_age < TRACK_RELOOK_FRAMES)
    return g.title;
  if (g.title_retry > 0) {
    g.title_retry--;
    return g.title;
  }
  g.title_retry = CHARSEL_RETRY;
  g.title_age = 0;
  if (g.title_handle) {
    p_gchandle_free(g.title_handle);
    g.title_handle = 0;
  }
  g.title = NULL;
  MonoObject *comp = component_of(find_named("Menu Camera"), g.title_type);
  if (!comp)
    return NULL;
  g.title = comp;
  g.title_handle = p_gchandle_new(comp, 0);
  return comp;
}

/* The camera that draws the title screen: the "Menu Camera" object's Camera
 * (the game's camera is not tagged MainCamera, so Camera.main is null). */
static MonoObject *menu_camera_now(void) {
  if (g.menu_camera && ++g.menu_camera_age < TRACK_RELOOK_FRAMES)
    return g.menu_camera;
  g.menu_camera_age = 0;
  if (g.menu_camera_handle) {
    p_gchandle_free(g.menu_camera_handle);
    g.menu_camera_handle = 0;
  }
  g.menu_camera = NULL;
  MonoObject *camera = component_of(find_named("Menu Camera"), g.camera_type);
  if (!camera)
    return NULL;
  g.menu_camera = camera;
  g.menu_camera_handle = p_gchandle_new(camera, 0);
  return camera;
}

int zv1_charsel_active(void) {
  if (g.giveup || !bind_classes())
    return 0;
  MonoObject *title = title_now();
  if (!title)
    return 0;
  float timer = 0.0f;
  p_field_get_value(title, g.f_title_timer, &timer);
  return timer == CHARSEL_STATE; /* the game's own test for this screen */
}

int zv1_charsel_step(int dir, float *x, float *y) {
  if (dir == 0 || !zv1_charsel_active())
    return 0;
  MonoObject *title = title_now();
  if (!title)
    return 0;
  MonoArray *list = NULL;
  p_field_get_value(title, g.f_title_list, &list);
  if (!list || !p_array_addr || !g.m_array_length || !g.m_world_to_viewport || !g.m_position)
    return 0;
  const int n = array_len(list);
  if (n < 2 || n > CHARSEL_MAX)
    return 0;

  MonoObject *models[CHARSEL_MAX];
  float p[CHARSEL_MAX][3];
  int have = 0;
  for (int i = 0; i < n; i++) {
    MonoObject *transform = array_ref(list, (uintptr_t)i);
    if (!transform)
      continue;
    float v[3];
    if (!invoke_struct(g.m_position, transform, v, sizeof v))
      continue;
    if (!sane(v[0]) || !sane(v[1]) || !sane(v[2]))
      continue;
    models[have] = transform;
    memcpy(p[have], v, sizeof v);
    have++;
  }
  if (have < 2)
    return 0;

  /* The chosen one is the model the game nudged forward in z (by 0.05). One
   * model has to stand out: on the frame the screen opens, before the game has
   * marked one, they are all level, and a tap then would pick the wrong one. */
  int chosen = 0;
  for (int i = 1; i < have; i++)
    if (p[i][2] > p[chosen][2])
      chosen = i;
  int marked = 0;
  for (int i = 0; i < have; i++)
    if (p[i][2] > p[chosen][2] - 0.001f)
      marked++;
  if (marked != 1)
    return 0;

  /* The next model along the row, by x: at the first and the last there is
   * nothing further that way, so the press does nothing (the screen has no
   * arrow there either). The menu camera stands beyond the row (its z is 45.4,
   * the models' 15.4) looking back along it, so world x runs the other way on
   * the screen: the character to the RIGHT is the one with the smaller x. */
  int best = -1;
  for (int i = 0; i < have; i++) {
    if (i == chosen)
      continue;
    const float dx = p[i][0] - p[chosen][0];
    if (dir > 0 ? dx >= -0.001f : dx <= 0.001f)
      continue;
    if (best < 0 || (dir > 0 ? p[i][0] > p[best][0] : p[i][0] < p[best][0]))
      best = i;
  }
  if (best < 0)
    return 0;

  static int logged;
  if (!logged++)
    debugPrintf("[track] the title screen's character select: %d models, left/right tap the neighbour\n",
                have);

  MonoObject *camera = menu_camera_now();
  if (!camera)
    return 0;
  float world[3];
  if (!head_at(models[best], 0.0f, world)) {
    /* No rig to read: his own place, at his feet, which the ray may still take. */
    world[0] = p[best][0];
    world[1] = p[best][1];
    world[2] = p[best][2];
  }
  void *args[1] = {world};
  MonoObject *boxed = invoke(g.m_world_to_viewport, camera, args);
  const float *vp = boxed ? p_object_unbox(boxed) : NULL;
  if (!vp || !sane(vp[0]) || !sane(vp[1]) || !(vp[2] > 0.0f))
    return 0;
  int vw, vh;
  dcr_window_size(&vw, &vh);
  const float px = vp[0] * (float)vw, py = (1.0f - vp[1]) * (float)vh;
  if (!sane(px) || !sane(py))
    return 0;
  if (px < 0.0f || px > (float)vw - 1.0f || py < 0.0f || py > (float)vh - 1.0f)
    return 0;
  *x = px;
  *y = py;
  return 1;
}

/* ----------------------------------------------------------------- the menus */
/* Four of the game's screens are buttons and nothing else: the title screen's
 * main menu (state 20: New Game, Resume, Options, How to Play), its options
 * screen (state 50: Controls, Difficulty, Lives, Music, Sound, Back), the level
 * select the character select opens (state 23: < number > and Go), and the
 * pause screen a level shows (Playercontrol.paused: Resume and Quit). Each of
 * them takes only taps -- the title screens raycast the first touch and act on
 * the TAG of the button it hits, the pause screen on its NAME -- and none of
 * them reads a key or an axis. So the port keeps the cursor for them: up/down
 * choose a button and the confirm button taps it, which is exactly what a
 * finger on it does. On the options screen left/right step between the buttons
 * that have a neighbour (the two toggles and Back); on the level select they
 * tap its own arrows, which is how the game steps the level.
 *
 * The cursor is the game's own glow (buttonLightA..D) on the main menu, which
 * is what it lights for a pressed button. The options and pause screens have
 * no such glow to spare (the options lights show the settings themselves, and
 * the pause screen has none at all), so there the arrow of the cursor overlay
 * marks the chosen button (zv1_cursor.c).
 *
 * The buttons are the scene's own objects, top to bottom as they stand on the
 * screen, and the tap goes to the middle of each one's collider -- that is the
 * point the game's own touch ray takes. Back is the one button whose place is
 * not read from its object: the game draws its back bar in the corner of the
 * frame, where the bar's transform does not project (see OPT_BACK_X). */
#define MENU_STATE 20.0f  /* TitleScreenManager.timer: the title screen's main menu */
#define OPT_STATE 50.0f   /* the same: its options screen */
#define LEVEL_STATE 23.0f /* the same: the level select, which the character select opens */

/* The main menu's own buttons and glows are k_menu_items, up with the character
 * select (the glow fields are bound there). */

/* The options screen, top to bottom. ControlsButton is the game's fifth row
 * (the control scheme); the two toggles stand side by side on the row below
 * Lives, and Back is the bar at the bottom -- the character select's own back
 * bar, which the options screen leaves on show. */
static const char *const k_opt_items[] = {
    "ControlsButton", "difficultyButton", "LivesButton", "option_music", "option_sound", "backButton",
};
#define OPT_ITEMS ((int)(sizeof k_opt_items / sizeof k_opt_items[0]))

/* The options screen's bottom row: the music toggle, the sound toggle and the
 * back bar. They are the only buttons with a neighbour beside them, so
 * left/right step round these three -- which is also how Back is reached
 * without walking down the whole column. The screen itself says which of them
 * is to the left of which (see zv1_nav_side): the row's order in the world is
 * the other way round on the frame. */
static const int k_opt_side[] = {3, 4, 5};
#define OPT_SIDE ((int)(sizeof k_opt_side / sizeof k_opt_side[0]))

/* Where the options screen draws Back: the character select's back bar, which
 * the game keeps in the corner of the frame rather than in the scene's own
 * layout. Asking the camera where the bar's transform is puts the point over
 * the "Lives" row, several hundred pixels from the button you can see, so the
 * bar is not found that way: its place is a fraction of the frame, measured
 * from the game's own screen -- the middle of the bar, which puts the arrow
 * just left of it over the bar's word. The port draws the frame at 16:9, as
 * the game does, so the fractions hold. */
#define OPT_BACK_X 0.117f
#define OPT_BACK_Y 0.910f

/* The level select's own arrows, left of and right of the number. */
#define LEVEL_LEFT "leftarrow"
#define LEVEL_RIGHT "rightarrow"

/* The pause screen, top to bottom: the children of the group the game calls
 * "paused". That group is itself called "quit", which is why they are looked
 * up through it rather than by name. */
static const char *const k_pause_items[] = {"resume", "quit"};
#define PAUSE_ITEMS ((int)(sizeof k_pause_items / sizeof k_pause_items[0]))

/* Light the game's own glow for the chosen button, and only that one: the
 * cursor is the highlight the game itself uses for a pressed button. A
 * selection of -1 (the cursor leaving the screen) puts them all out. */
static void menu_highlight(MonoObject *title) {
  if (!title || !g.m_go_active)
    return;
  for (int i = 0; i < MENU_ITEMS; i++) {
    if (!g.f_menu_light[i])
      continue;
    MonoObject *light = NULL;
    p_field_get_value(title, g.f_menu_light[i], &light);
    if (!light)
      continue;
    uint8_t on = i == g.nav_sel;
    void *args[1] = {&on};
    invoke(g.m_go_active, light, args);
  }
}

/* Which screen is up, from the game's own state: the title screen's two are
 * the `timer` of TitleScreenManager (on "Menu Camera", which exists only
 * there), and the pause screen is the `paused` flag the game sets when its
 * pause button is touched -- on the character's own script. */
static int screen_now(void) {
  if (g.giveup || !bind_classes())
    return ZV1_NAV_NONE;
  MonoObject *title = title_now();
  if (title) {
    float timer = 0.0f;
    p_field_get_value(title, g.f_title_timer, &timer);
    if (timer == MENU_STATE)
      return ZV1_NAV_MAIN;
    if (timer == OPT_STATE)
      return ZV1_NAV_OPTIONS;
    if (timer == LEVEL_STATE)
      return ZV1_NAV_LEVEL;
  }
  if (!g.f_paused)
    return ZV1_NAV_NONE;
  if (g.kind != P_SCRIPT)
    locate(); /* the flag is on the character's own script */
  if (g.kind != P_SCRIPT || !g.obj)
    return ZV1_NAV_NONE;
  uint8_t paused = 0;
  p_field_get_value(g.obj, g.f_paused, &paused);
  return paused ? ZV1_NAV_PAUSE : ZV1_NAV_NONE;
}

static int nav_count(int screen) {
  if (screen == ZV1_NAV_MAIN)
    return MENU_ITEMS;
  if (screen == ZV1_NAV_OPTIONS)
    return OPT_ITEMS;
  if (screen == ZV1_NAV_PAUSE)
    return PAUSE_ITEMS;
  return 0;
}

static const char *nav_name(int screen, int i) {
  if (screen == ZV1_NAV_MAIN)
    return i >= 0 && i < MENU_ITEMS ? k_menu_items[i].button : "";
  if (screen == ZV1_NAV_OPTIONS)
    return i >= 0 && i < OPT_ITEMS ? k_opt_items[i] : "";
  if (screen == ZV1_NAV_PAUSE)
    return i >= 0 && i < PAUSE_ITEMS ? k_pause_items[i] : "";
  return "";
}

/* The camera the screen draws through: the game's "Menu Camera" for the title
 * screen's two, and the character's own for the pause screen (the game's pause
 * ray goes through that one). */
static MonoObject *nav_camera(int screen) {
  if (screen == ZV1_NAV_PAUSE)
    return camera_now(g.kind == P_SCRIPT ? g.obj : NULL);
  return menu_camera_now();
}

static int project(MonoObject *camera, const float *world, float *x, float *y);
static MonoObject *opt_back(void);

/* One button's transform, or NULL when the screen does not have it up. */
static MonoObject *nav_transform(int screen, int i) {
  if (screen == ZV1_NAV_PAUSE) {
    MonoObject *group = find_named("paused");
    MonoObject *root = group ? invoke(g.m_go_transform, group, NULL) : NULL;
    MonoObject *quit = child_of(root, "quit");
    return quit ? child_of(quit, i == 0 ? "resume" : "quit") : NULL;
  }
  if (screen == ZV1_NAV_OPTIONS && i == OPT_ITEMS - 1)
    return opt_back();
  const char *name = nav_name(screen, i);
  MonoObject *go = name[0] ? find_named(name) : NULL;
  return go ? invoke(g.m_go_transform, go, NULL) : NULL;
}

/* The world point the camera looks at, in view pixels (y down), before anything
 * is said about the frame. 0 when it is behind the camera, or the camera cannot
 * be asked. */
static int project_raw(MonoObject *camera, const float *world, float *x, float *y) {
  if (!camera || !g.m_world_to_viewport)
    return 0;
  if (!sane(world[0]) || !sane(world[1]) || !sane(world[2]))
    return 0;
  float point[3] = {world[0], world[1], world[2]};
  void *args[1] = {point};
  MonoObject *boxed = invoke(g.m_world_to_viewport, camera, args);
  const float *vp = boxed ? p_object_unbox(boxed) : NULL;
  if (!vp || !sane(vp[0]) || !sane(vp[1]) || !(vp[2] > 0.0f))
    return 0;
  int vw, vh;
  dcr_window_size(&vw, &vh);
  if (vw <= 0 || vh <= 0)
    return 0;
  *x = vp[0] * (float)vw;
  *y = (1.0f - vp[1]) * (float)vh;
  return sane(*x) && sane(*y);
}

/* A world point as view pixels (y down). 0 when the camera cannot see it --
 * the screen is between two states, the point is behind the camera, or it is
 * off the screen (a tap there would not reach the game's own ray either). */
static int project(MonoObject *camera, const float *world, float *x, float *y) {
  float px = 0.0f, py = 0.0f;
  if (!project_raw(camera, world, &px, &py))
    return 0;
  int vw, vh;
  dcr_window_size(&vw, &vh);
  if (px < 0.0f || px > (float)vw - 1.0f || py < 0.0f || py > (float)vh - 1.0f)
    return 0;
  *x = px;
  *y = py;
  return 1;
}

/* The middle of a button, in world space: the middle of the collider the game's
 * own touch ray has to hit. That is not always where the object's transform
 * sits -- the back bar's hangs off one end of it -- so the collider's bounds
 * are asked for first where the build has them (this one's UnityEngine has
 * dropped `Collider.bounds`, as it dropped `Renderer.bounds`), and the
 * transform is the fallback. 0 when neither can be read. */
static int centre_of(MonoObject *transform, float *world) {
  MonoObject *go = transform && g.m_get_go ? invoke(g.m_get_go, transform, NULL) : NULL;
  if (go && g.collider_type && g.m_get_component && g.m_get_bounds) {
    MonoObject *collider = component_of(go, g.collider_type);
    MonoObject *boxed = collider ? invoke(g.m_get_bounds, collider, NULL) : NULL;
    /* Bounds: center (x, y, z), then its extents */
    const float *bounds = boxed ? p_object_unbox(boxed) : NULL;
    if (bounds && sane(bounds[0]) && sane(bounds[1]) && sane(bounds[2])) {
      world[0] = bounds[0];
      world[1] = bounds[1];
      world[2] = bounds[2];
      return 1;
    }
  }
  return transform && invoke_struct(g.m_position, transform, world, 3 * sizeof(float));
}

/* What the last look at Back picked, for debug.log: the bar, or the panel. */
static char g_opt_back_pick[48];

/* Where a button of the screen is, in view pixels: the middle of its collider,
 * projected. The options screen's Back is the exception: the bar is drawn in
 * the corner of the frame, not where its transform projects, so its point is
 * that corner (OPT_BACK_X). 0 when the button or the camera cannot be read. */
static int nav_point(int screen, int i, float *x, float *y) {
  MonoObject *transform = nav_transform(screen, i);
  if (!transform)
    return 0;
  if (screen == ZV1_NAV_OPTIONS && i == OPT_ITEMS - 1) {
    int vw, vh;
    dcr_window_size(&vw, &vh);
    if (vw <= 0 || vh <= 0)
      return 0;
    *x = OPT_BACK_X * (float)vw;
    *y = OPT_BACK_Y * (float)vh;
    static int told; /* once: where debug.log should say Back is */
    if (!told++)
      debugPrintf("[track] the options Back: %s, at (%.0f, %.0f) of the %d x %d frame\n",
                  g_opt_back_pick, *x, *y, vw, vh);
    return 1;
  }
  float world[3];
  if (!centre_of(transform, world))
    return 0;
  return project(nav_camera(screen), world, x, y);
}

/* The options screen's Back: the character select's back bar, which the screen
 * leaves on show. A name alone is not enough to find it: the level's own
 * objects carry "backButton" too (a vehicle's way out does), and
 * GameObject.Find answers whichever of them is active. So the bar is asked for
 * by its place in the title screen's hierarchy first, and by the plain name (or
 * the menu's backdrop panel, "menuGeo") only when that does not answer. Where
 * it ends up on the frame is not read from it -- see OPT_BACK_X. */
static MonoObject *opt_back(void) {
  static const char *const k_names[] = {"CHARACTERSELECT/backButton", "backButton", "menuGeo"};
  for (unsigned i = 0; i < sizeof k_names / sizeof k_names[0]; i++) {
    MonoObject *go = find_named(k_names[i]);
    MonoObject *transform = go ? invoke(g.m_go_transform, go, NULL) : NULL;
    if (transform) {
      snprintf(g_opt_back_pick, sizeof g_opt_back_pick, "%s", k_names[i]);
      return transform;
    }
  }
  snprintf(g_opt_back_pick, sizeof g_opt_back_pick, "nothing");
  return NULL;
}

/* The screen that is up, with the cursor put back on its first button whenever
 * a screen opens, and the main menu's glow lit for it (or put out when the
 * cursor leaves that screen). Everything below asks this, so the answer is the
 * same for all of them in a frame. */
static int nav_screen(void) {
  const int screen = screen_now();
  if (screen != g.nav_screen) {
    const int was = g.nav_screen;
    g.nav_screen = screen;
    g.nav_sel = 0;
    if (screen == ZV1_NAV_MAIN) {
      menu_highlight(title_now());
    } else if (was == ZV1_NAV_MAIN) {
      g.nav_sel = -1; /* out: no button of that menu is the chosen one any more */
      menu_highlight(title_now());
      g.nav_sel = 0;
    }
    static unsigned logged;
    if (screen != ZV1_NAV_NONE && !(logged & (1u << screen))) {
      logged |= 1u << screen;
      if (screen == ZV1_NAV_MAIN)
        debugPrintf("[track] the main menu: %d buttons, the game's glow marks the chosen one\n",
                    MENU_ITEMS);
      else if (screen == ZV1_NAV_OPTIONS)
        debugPrintf("[track] the options menu: %d buttons, an arrow marks the chosen one, "
                    "left/right step the toggles and Back\n",
                    OPT_ITEMS);
      else if (screen == ZV1_NAV_LEVEL)
        debugPrintf("[track] the level select: left/right tap the arrows beside the number\n");
      else
        debugPrintf("[track] the pause screen: %d buttons, an arrow marks the chosen one, "
                    "left/right step between them\n",
                    PAUSE_ITEMS);
    }
  }
  return screen;
}

int zv1_nav_screen(void) { return nav_screen(); }

int zv1_nav_step(int dir) {
  if (dir == 0)
    return 0;
  const int screen = nav_screen();
  const int n = nav_count(screen);
  if (n <= 0)
    return 0;
  int sel = g.nav_sel + (dir < 0 ? -1 : 1);
  if (sel < 0)
    sel = n - 1; /* round: up from the first is the last, and back */
  else if (sel >= n)
    sel = 0;
  if (sel == g.nav_sel)
    return 0;
  g.nav_sel = sel;
  if (screen == ZV1_NAV_MAIN)
    menu_highlight(title_now());
  return 1;
}

const char *zv1_nav_selected(void) { return nav_name(nav_screen(), g.nav_sel); }

int zv1_nav_tap(float *x, float *y) {
  const int screen = nav_screen();
  if (screen == ZV1_NAV_NONE || nav_count(screen) <= 0)
    return 0;
  if (nav_point(screen, g.nav_sel, x, y))
    return 1;
  static int told;
  if (!told++)
    debugPrintf("[track] the menu button \"%s\" is not in the scene: nothing to tap\n",
                nav_name(screen, g.nav_sel));
  return 0;
}

/* Where the arrow that marks the chosen button goes: just to the left of it, at
 * its height. 0 for the main menu (the game's glow is its cursor) and when no
 * such screen is up. */
int zv1_nav_cursor(float *x, float *y) {
  const int screen = nav_screen();
  if (screen != ZV1_NAV_OPTIONS && screen != ZV1_NAV_PAUSE)
    return 0;
  float px = 0.0f, py = 0.0f;
  if (!nav_point(screen, g.nav_sel, &px, &py))
    return 0;
  int vw, vh;
  dcr_window_size(&vw, &vh);
  const float scale = (float)vh / 720.0f;
  *x = px - 46.0f * scale;
  *y = py - 10.0f * scale;
  /* Back's bar sits in the corner of the frame, so the arrow's place just left
   * of it can be off the edge: it is kept on the screen, over the bar. */
  if (*x < 2.0f)
    *x = 2.0f;
  if (*y < 2.0f)
    *y = 2.0f;
  return 1;
}

/* Left/right: the buttons that stand side by side. On the options screen that
 * is the music toggle, the sound toggle and Back (the only buttons with a
 * neighbour beside them); on the pause screen it is both of its buttons. Which
 * way is which is read from the screen rather than assumed: the menus' camera
 * looks back along the menu, so world x runs the other way on the frame, and a
 * press goes to the nearest of them on that side, wrapping round at the end of
 * the row. 0 when nothing there stands side by side, or the cursor's own place
 * cannot be read. */
int zv1_nav_side(int dir) {
  if (dir == 0)
    return 0;
  const int screen = nav_screen();
  const int n = nav_count(screen);
  int items[8], count = 0;
  if (screen == ZV1_NAV_OPTIONS) {
    for (int i = 0; i < OPT_SIDE && count < 8; i++)
      items[count++] = k_opt_side[i];
  } else if (screen == ZV1_NAV_PAUSE) {
    for (int i = 0; i < n && count < 8; i++)
      items[count++] = i;
  } else {
    return 0;
  }
  if (count < 2)
    return 0;
  float here = 0.0f, here_y = 0.0f;
  if (!nav_point(screen, g.nav_sel, &here, &here_y))
    return 0;
  int best = -1, wrap = -1;
  float best_dx = 0.0f, wrap_x = 0.0f;
  for (int k = 0; k < count; k++) {
    const int i = items[k];
    if (i == g.nav_sel)
      continue;
    float x = 0.0f, y = 0.0f;
    if (!nav_point(screen, i, &x, &y))
      continue;
    const float dx = x - here;
    if (dir > 0 ? dx > 1.0f : dx < -1.0f) {
      if (best < 0 || (dir > 0 ? dx < best_dx : dx > best_dx)) {
        best = i;
        best_dx = dx;
      }
    } else if (wrap < 0 || (dir > 0 ? x < wrap_x : x > wrap_x)) {
      /* nothing further that way: it wraps round to the far end of the row */
      wrap = i;
      wrap_x = x;
    }
  }
  if (best < 0)
    best = wrap;
  if (best < 0 || best == g.nav_sel)
    return 0;
  g.nav_sel = best;
  return 1;
}

/* The level select (what the character select opens when there is a record to
 * continue): left/right tap its own "<" or ">" button, which is what a finger
 * on it does -- the game steps 1, 5, 10, 15 ... itself. The point is the middle
 * of the arrow's collider, in view pixels; 0 when that screen is not up or the
 * arrow cannot be reached. */
int zv1_nav_arrow(int dir, float *x, float *y) {
  if (dir == 0)
    return 0;
  const int screen = nav_screen();
  if (screen != ZV1_NAV_LEVEL)
    return 0;
  const char *name = dir < 0 ? LEVEL_LEFT : LEVEL_RIGHT;
  MonoObject *go = find_named(name);
  MonoObject *transform = go ? invoke(g.m_go_transform, go, NULL) : NULL;
  if (!transform) {
    static int told;
    if (!told++)
      debugPrintf("[track] the level select's \"%s\" is not in the scene: nothing to tap\n",
                  name);
    return 0;
  }
  float world[3];
  if (!centre_of(transform, world))
    return 0;
  return project(nav_camera(screen), world, x, y);
}

static int place(float *x, float *y) {
  MonoObject *transform = NULL, *script = NULL;
  if (!player_transform(&transform, &script))
    return 0;
  float pos[3];
  if (!invoke_struct(g.m_position, transform, pos, sizeof pos))
    return 0;
  if (!sane(pos[0]) || !sane(pos[1]) || !sane(pos[2]))
    return 0;
  read_flags(script);

  int anchor = ANCHOR_RAISE;
  float world[3] = {pos[0], pos[1], pos[2]};
  MonoObject *animation = NULL;
  if (script && g.f_my_animation)
    p_field_get_value(script, g.f_my_animation, &animation);
  if (!animation && g.m_get_animation)
    animation = invoke(g.m_get_animation, transform, NULL);
  if (box_top(animation, world))
    anchor = ANCHOR_BOX;
  else if (head_point(transform, world))
    anchor = ANCHOR_HEAD;

  MonoObject *camera = camera_now(script);
  if (!camera)
    return 0;
  void *args[1] = {world};
  MonoObject *boxed = invoke(g.m_world_to_viewport, camera, args);
  if (!boxed)
    return 0;
  const float *vp = p_object_unbox(boxed);
  if (!vp || !sane(vp[0]) || !sane(vp[1]))
    return 0;

  int vw, vh;
  dcr_window_size(&vw, &vh);
  const DcrConfig *c = dcr_config();
  /* viewport: y up; the touch: y down. [buttons] player_offset is a fraction
   * of the screen, so negative y raises the tap. */
  float px = vp[0] * (float)vw + c->player_off_x * (float)vw;
  float py = (1.0f - vp[1]) * (float)vh + c->player_off_y * (float)vh;
  if (anchor == ANCHOR_RAISE)
    py -= PLAYER_TOP_FRACTION * (float)vh; /* his transform is at his feet */
  if (!sane(px) || !sane(py))
    return 0;

  /* A door or a vehicle he is close enough to enter: put the touch in the
   * middle of it instead of on his head. The game's own reach check decides
   * (see scan_objects), so this only happens when the game would let him in.
   * Checked every frame while the button is held: it reads the game's list of
   * houses, so a quick press or walking in does not have to wait for a rescan. */
  if (c->tap_objects) {
    scan_objects(camera, script, pos);
    if (g.obj_ok != g.obj_was && g.obj_logs++ < 8) {
      if (g.obj_ok)
        debugPrintf("[track] he can enter \"%s\": the tap moves onto it\n", g.obj_name);
      else
        debugPrintf("[track] no door or vehicle in reach: the tap is back on him\n");
    }
    g.obj_was = g.obj_ok;
    if (g.obj_ok) {
      float centre[3] = {g.obj_x, g.obj_y, g.obj_z};
      void *args2[1] = {centre};
      MonoObject *c_boxed = invoke(g.m_world_to_viewport, camera, args2);
      const float *c_vp = c_boxed ? p_object_unbox(c_boxed) : NULL;
      if (c_vp && sane(c_vp[0]) && sane(c_vp[1]) && c_vp[2] > 0.0f) {
        const float ox = c_vp[0] * (float)vw, oy = (1.0f - c_vp[1]) * (float)vh;
        if (ox >= 0.0f && ox <= (float)vw - 1.0f && oy >= 0.0f && oy <= (float)vh - 1.0f) {
          px = ox;
          py = oy;
        }
      }
    }
  } else {
    g.obj_ok = 0;
    g.obj_was = 0;
  }

  if (anchor != g.last_anchor) {
    g.last_anchor = anchor;
    debugPrintf("[track] the tap is on %s\n", k_anchor_text[anchor]);
  }
  g.last_x = px;
  g.last_y = py;
  g.last_ok = 1;
  g.last_misses = 0;
  *x = px;
  *y = py;
  return 1;
}

/* The last place read from the game, while reads are failing (the level is
 * changing): the touch stays on him instead of jumping to the fixed
 * [buttons] player_pos. 0 when there is nothing worth reusing -- and then the
 * character is looked up afresh, because whatever was held is gone. */
static int hold_last(float *x, float *y) {
  if (!g.last_ok || g.last_misses >= TRACK_HOLD_FRAMES) {
    if (g.last_ok) /* it was there and now is not: look it up afresh */
      drop_player();
    return 0;
  }
  g.last_misses++;
  *x = g.last_x;
  *y = g.last_y;
  return 1;
}

const char *zv1_track_anchor(void) {
  return g.obj_ok ? "the door he can enter" : k_anchor_text[g.last_anchor];
}

int zv1_track_inside(void) { return g.inside; }

/* Called about once a second whether or not the button is held. Mono starts
 * after the first frames and the game's scripts load after that, so a first
 * press during the title screen cannot be read at all -- and the tap then went
 * to the fixed [buttons] player_pos for the rest of the run, because the lookup
 * only ever happened while the button was down. Looking once a second instead
 * means the first press already has the character. Cheap after the first time:
 * the classes and the object stay bound. */
void zv1_track_warmup(void) {
  if (g.giveup || !dcr_config()->track_player)
    return;
  if (!bind_classes())
    return;
  locate();
}

int zv1_track_player(float *x, float *y) {
  if (g.giveup || !dcr_config()->track_player)
    return 0;
  if (!bind_classes())
    return hold_last(x, y);
  if (locate() && place(x, y))
    return 1;
  return hold_last(x, y);
}

