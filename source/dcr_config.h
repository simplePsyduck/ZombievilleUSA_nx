/* dcr_config.h -- the user's settings, from <game folder>/config.ini (dcr_config.c). */
#ifndef DCR_USER_CONFIG_H
#define DCR_USER_CONFIG_H
#include <stdint.h>

/* The game's on-screen buttons, which a controller presses by touching them
 * (its scripts call them leftButton2, rightButton2, redButton1, greenButton1
 * and pauseButton). Each has a position, [buttons], and the Switch buttons that
 * press it, [gamepad]. */
enum { TG_LEFT, TG_RIGHT, TG_RED, TG_GREEN, TG_PAUSE, TG_COUNT };

typedef struct {
  char locale[8];   /* [game] language: "en", "fr"... ("" = the console's language) */
  int touch;        /* [controls] touchscreen */
  int res_w, res_h; /* [display] resolution */
  int boost;        /* [performance] boost_cpu_when_loading */
  int gl_selftest;  /* [debug] gl_selftest */
  int boot_log;     /* [debug] boot_log_on_screen */
  int log_jni;      /* [debug] log_java_calls */
  int log_touch;    /* [debug] log_touches */

  /* [gamepad]: for each on-screen button, the set of Switch buttons
   * (HidNpadButton bits) that press it; 0 = unassigned */
  uint64_t tg_map[TG_COUNT];
  /* [buttons]: where each on-screen button is, as a fraction of the screen
   * (x from the left, y from the top) */
  float tg_x[TG_COUNT], tg_y[TG_COUNT];
  uint64_t learn_chord;  /* [buttons] learn: all of these held starts learn mode */
  uint64_t capture_btn;  /* [debug] screenshot_button (0 = none) */

  /* [gamepad] tap_player: the Switch buttons that put a touch on the player
   * character itself (the top centre of it) and keep it there while held --
   * zv1_track.c reads its place from the game, so the touch follows it. */
  uint64_t tap_player;
  /* [buttons]: where that tap goes when the character cannot be found, the
   * game object that carries the player's script (its tag or its name), and
   * how far from the top centre of the character the tap sits (a fraction of
   * the screen: x right, y down, so a negative y raises it). */
  int track_player;
  char player_object[32];
  float player_x, player_y;
  float player_off_x, player_off_y;
  /* [buttons] tap_objects: when he is within the game's own reach of a house
   * door (1.5) or a vehicle (1.8), put the tap in the middle of it instead of
   * on his head, so [gamepad] tap_player opens it. */
  int tap_objects;

  /* [gamepad] tap_weapon: the Switch buttons that tap the game's weapon
   * button -- near the top left corner of the screen, [buttons] weapon_pos --
   * once per press. */
  uint64_t tap_weapon;
  float weapon_x, weapon_y;

  /* [gamepad] character_left/character_right: the Switch buttons that pick the
   * character next to the chosen one on the title screen's character select,
   * as a tap on that character does -- one character a press. The left/right
   * buttons above do it too while that screen is up (and the left stick, if
   * they carry it); buttons given here do nothing else, anywhere. */
  uint64_t char_left, char_right;

  /* [gamepad] menu_up/menu_down/menu_ok: the game's menus -- the title
   * screen's main menu and options, the level select and the pause screen.
   * Up/down move the cursor -- the game's own button glow, or the overlay's
   * arrow -- between the buttons, wrapping round at the ends, and menu_ok taps
   * the chosen one; those inputs do nothing else there. Left/right step between
   * the buttons that stand side by side -- the options screen's toggles and
   * Back, and the pause screen's two, which is why that screen is left/right
   * instead of up/down -- and tap the level select's arrows, whose Go is left to
   * the red button (menu_ok is not held back there). The walk buttons are held
   * off while one of those screens is up. */
  uint64_t menu_up, menu_down, menu_ok;

  /* [mouse]: the right stick as a pointer for the touchscreen */
  int mouse;             /* enabled */
  int mouse_stick;       /* 0 right, 1 left */
  float mouse_speed;     /* multiplier */
  float mouse_deadzone;
  uint64_t mouse_tap;    /* Switch buttons that tap at the cursor (hold: drag) */
  int mouse_cursor;      /* draw the cursor */
  float mouse_size;      /* cursor size multiplier */
  float mouse_hide_s;    /* seconds idle before the cursor hides (0: never) */
} DcrConfig;

/* Read config.ini (writing it with the defaults first). Early in main(). */
void dcr_config_load(void);
const DcrConfig *dcr_config(void);
const char *dcr_target_name(int t);                    /* "left", "right", "red", "green", "pause" */
void dcr_config_set_target(int t, float x, float y);   /* learn mode: use and remember a position */

#endif
