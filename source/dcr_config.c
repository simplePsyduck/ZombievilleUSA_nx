/* dcr_config.c -- Zombieville USA's config.ini, on the runtime's INI engine
 * (runtime/source/rt_cfg.c). MIT.
 *
 * [gamepad] names the game's own controller inputs and gives each the Switch
 * buttons that press it, as a comma separated list ("Y, ZL"): the same Switch
 * button may appear under several in-game buttons, and one in-game button may
 * have several Switch buttons. [mouse] is the right stick as a pointer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <switch.h>

#include "dcr_config.h"
#include "rt_cfg.h"
#include "util.h"

static DcrConfig g_cfg = {.touch = 1, .res_w = 1280, .res_h = 720, .boost = 0,
                          .mouse = 1, .mouse_speed = 1.0f, .mouse_deadzone = 0.15f, .mouse_cursor = 1,
                          .mouse_size = 1.0f, .mouse_hide_s = 3.0f,
                          .track_player = 1, .player_object = "hick", .player_x = 0.50f,
                          .player_y = 0.34f, .player_off_x = 0.0f, .player_off_y = 0.0f, .tap_objects = 1,
                          .weapon_x = 0.089f, .weapon_y = 0.129f};

const DcrConfig *dcr_config(void) { return &g_cfg; }

/* the text of each list, kept until apply() turns it into bits */
static char t_tap[64], t_capture[24], t_stick[8], t_learn[40], t_pobj[32], t_ppos[24], t_poff[24],
    t_wpos[24], t_pos[TG_COUNT][24];

#define SWITCH_BUTTONS \
  "A, B, X, Y, L, R, ZL, ZR, Plus, Minus, Up, Down, Left, Right, LStick, RStick; Up/Down/Left/Right are the D-pad"
#define GP_ROW(key, def, help) \
  {"gamepad", key, def, help, CFG_TEXT, NULL, NULL, 0, 0, 0, 0}

static const CfgOpt k_opts[] = {
    {"game", "language", "auto",
     "auto (the console's language) or a code such as en, fr, de, es, it, pt, ja, ko, zh.",
     CFG_TEXT, NULL, NULL, 0, 0, 0, 0},
    {"controls", "touchscreen", "true",
     "The touchscreen plays the game (handheld), as on a phone.",
     CFG_BOOL, NULL, &g_cfg.touch, 0, 0, 0, 0},

    /* ---- [gamepad] ---- */
    GP_ROW("left", "Left, LStickLeft",
           "The game has no controller support of its own: a controller presses its on-screen\n"
           "# buttons by touching them. For each on-screen button, the Switch buttons that press it.\n"
           "# Switch buttons: " SWITCH_BUTTONS ".\n"
           "# Also LStickLeft, LStickRight, LStickUp, LStickDown (the left stick as buttons).\n"
           "# Give one on-screen button several Switch buttons with a comma (red = Y, ZL), and the\n"
           "# same Switch button to several on-screen buttons if you like. none = unassigned.\n"
           "#\n"
           "# left, right: the arrow buttons that walk."),
    GP_ROW("right", "Right, LStickRight", NULL),
    GP_ROW("red", "Y", "red, green: the two coloured buttons."),
    GP_ROW("green", "B, A", NULL),
    GP_ROW("pause", "Plus",
           "pause: the game's pause button, the two bars at the top middle of the screen\n"
           "# ([buttons] pause_pos)."),
    GP_ROW("tap_player", "Up, LStickUp",
           "A touch on the player character itself: while one of these Switch buttons is held,\n"
           "# a finger rests on the top of the character and moves with it (to shoot straight\n"
           "# up over its head, say). It needs no position below: the port reads the character's\n"
           "# place from the game ([buttons] track_player, player_offset). none = off."),
    GP_ROW("weapon", "ZL, X",
           "The game's weapon icon, in the top left corner of the screen: each press of one of\n"
           "# these Switch buttons is one tap on it ([buttons] weapon_pos), and holding the button\n"
           "# down does not tap again. none = off."),
    GP_ROW("character_left", "none",
           "The title screen's character select (New Game) chooses by tapping one of the seven\n"
           "# characters standing in a row; it has no arrows or keys of its own. Each press of one\n"
           "# of these Switch buttons is one tap on the character to the left of the chosen one --\n"
           "# one character a press, nothing past the first one. The left and right buttons above\n"
           "# do this too while that screen is up (with the left stick, if they carry it), and\n"
           "# still walk everywhere else; buttons given here do nothing else. none = off."),
    GP_ROW("character_right", "none", NULL),
    GP_ROW("menu_up", "Up, LStickUp",
           "The game's menus have no cursor of their own: their buttons are chosen by\n"
           "# tapping them. While one of them is up -- the title screen's main menu (New\n"
           "# Game, Resume, Options, How to Play), its options screen (Controls,\n"
           "# Difficulty, Lives, Music, Sound, Back), the level select (< 5 > and Go) or\n"
           "# the pause screen (Resume, Quit) -- each press of one of these Switch buttons\n"
           "# moves the cursor one button up, and menu_down one down; past the first it\n"
           "# goes round to the last, and past the last to the first. menu_ok then taps the\n"
           "# button it marks (the game's own glow on the main menu, an arrow on the\n"
           "# options screen), as a finger on it does. Left/right step between the buttons\n"
           "# that stand side by side: the options screen's music toggle, sound toggle and\n"
           "# Back (the only buttons with a neighbour), and the pause screen's Resume and\n"
           "# Quit, which is why that screen is left/right rather than up/down. On the level\n"
           "# select left/right tap its arrows, and its Go stays the red button's touch: the\n"
           "# confirm button is not held back there, as it is on the other screens. The walk\n"
           "# buttons are held off while one of those screens is up. Those inputs do nothing\n"
           "# else on those screens: up/down do not touch the character and menu_ok does not\n"
           "# press the green button. none = off."),
    GP_ROW("menu_down", "Down, LStickDown", NULL),
    GP_ROW("menu_ok", "A", NULL),

    /* ---- [buttons] ---- */
    {"buttons", "left_pos", "0.07, 0.86",
     "Where each on-screen button is, as a fraction of the screen: x from the left, y from the\n"
     "# top, e.g. 0.5, 0.5 is the middle. These are a first guess: run learn (below) once, or\n"
     "# read the positions from debug.log with [debug] log_touches = true.",
     CFG_TEXT, NULL, t_pos[TG_LEFT], 0, 0, sizeof t_pos[0], 0},
    {"buttons", "right_pos", "0.20, 0.86", NULL, CFG_TEXT, NULL, t_pos[TG_RIGHT], 0, 0, sizeof t_pos[0], 0},
    {"buttons", "red_pos", "0.80, 0.86", NULL, CFG_TEXT, NULL, t_pos[TG_RED], 0, 0, sizeof t_pos[0], 0},
    {"buttons", "green_pos", "0.92, 0.86", NULL, CFG_TEXT, NULL, t_pos[TG_GREEN], 0, 0, sizeof t_pos[0], 0},
    {"buttons", "pause_pos", "0.558, 0.083", NULL, CFG_TEXT, NULL, t_pos[TG_PAUSE], 0, 0, sizeof t_pos[0], 0},
    {"buttons", "learn", "L, R, Minus",
     "Learn the positions: hold ALL of these Switch buttons together (here L + R + Minus), then\n"
     "# touch the on-screen buttons with a finger, one tap each, in this order: left, right,\n"
     "# red, green, pause. Each tap is a short rumble; after the last one a long rumble and the\n"
     "# positions are saved here. The same chord again cancels. none = off.",
     CFG_TEXT, NULL, t_learn, 0, 0, sizeof t_learn, 0},
    {"buttons", "track_player", "true",
     "Read the player character's place on the screen from the game itself, so the\n"
     "# [gamepad] tap_player touch follows it.",
     CFG_BOOL, NULL, &g_cfg.track_player, 0, 0, 0, 0},
    {"buttons", "player_object", "hick",
     "The game object that carries the player's script, by its name. This game names the\n"
     "# character after his skin; \"hick\" is the default one, and the port also tries the\n"
     "# other skins' names by itself. Only [gamepad] tap_player uses it.",
     CFG_TEXT, NULL, t_pobj, 0, 0, sizeof t_pobj, 0},
    {"buttons", "player_pos", "0.50, 0.34",
     "Where [gamepad] tap_player touches when tracking is off or the character is not\n"
     "# found: a fraction of the screen, as the positions above. The camera keeps him\n"
     "# about a third of the way down the screen, so that is where the top of him is.",
     CFG_TEXT, NULL, t_ppos, 0, 0, sizeof t_ppos, 0},
    {"buttons", "player_offset", "0.000, 0.000",
     "A nudge for the [gamepad] tap_player touch, relative to the top of the character, as\n"
     "# a fraction of the screen (x from the left, y from the top, both may be negative):\n"
     "# 0, 0 is the top of him, positive y is lower, so a negative y raises the touch above\n"
     "# his head. If debug.log says the game has no usable animation box, the touch sits a\n"
     "# character's height above the character's transform instead, which is right only if\n"
     "# that transform is at his feet: use this to move the touch onto him.",
     CFG_TEXT, NULL, t_poff, 0, 0, sizeof t_poff, 0},
    {"buttons", "tap_objects", "true",
     "When the character is close enough for the game to let him in -- a house's door\n"
     "# within 1.5 world units of him, a vehicle within 1.8 -- the [gamepad] tap_player\n"
     "# touch goes into the middle of that doorway/vehicle instead of to his head, so\n"
     "# the up button opens it. Out of reach the touch stays on his head.",
     CFG_BOOL, NULL, &g_cfg.tap_objects, 0, 0, 0, 0},
    {"buttons", "weapon_pos", "0.089, 0.129",
     "Where [gamepad] weapon taps: the middle of the weapon icon in the top left corner,\n"
     "# as a fraction of the screen.",
     CFG_TEXT, NULL, t_wpos, 0, 0, sizeof t_wpos, 0},

    /* ---- [mouse] ---- */
    {"mouse", "enabled", "true",
     "The right stick moves a cursor over the screen, and the tap buttons below touch\n"
     "# it, as a finger would (hold one to drag): to shoot at the zombies.",
     CFG_BOOL, NULL, &g_cfg.mouse, 0, 0, 0, 0},
    {"mouse", "stick", "right", "Which stick moves the cursor: right or left.", CFG_TEXT, NULL, t_stick, 0, 0,
     sizeof t_stick, 0},
    {"mouse", "tap", "ZR",
     "Switch buttons that tap at the cursor (a comma separated list, as above).",
     CFG_TEXT, NULL, t_tap, 0, 0, sizeof t_tap, 0},
    {"mouse", "speed", "1.0", "Cursor speed: 1.0 crosses the screen in about 1.5 s at full tilt.", CFG_FLOAT,
     NULL, &g_cfg.mouse_speed, 0.2f, 5.0f, 0, 0},
    {"mouse", "deadzone", "0.15", "Stick travel ignored around the centre (0 to 0.5).", CFG_FLOAT, NULL,
     &g_cfg.mouse_deadzone, 0.0f, 0.5f, 0, 0},
    {"mouse", "show_cursor", "true", "Draw the cursor.", CFG_BOOL, NULL, &g_cfg.mouse_cursor, 0, 0, 0, 0},
    {"mouse", "cursor_size", "1.0", "Size of the cursor.", CFG_FLOAT, NULL, &g_cfg.mouse_size, 0.5f, 3.0f, 0, 0},
    {"mouse", "hide_after", "3",
     "Seconds without moving or tapping before the cursor hides (0: never).",
     CFG_FLOAT, NULL, &g_cfg.mouse_hide_s, 0.0f, 60.0f, 0, 0},

    {"display", "resolution", "720", CFG_HELP_RESOLUTION, CFG_CHOICE, "720,1080,auto", NULL, 0, 0, 0, 0},
    {"performance", "boost_cpu_when_loading", "false",
     "CPU at 1785 MHz while the game starts (until its first picture) and\n"
     "# inside loading frames (those over 50 ms), normal otherwise. Off by default:\n"
     "# it uses more battery.",
     CFG_BOOL, NULL, &g_cfg.boost, 0, 0, 0, 0},
    CFG_ROW_GL_SELFTEST(&g_cfg.gl_selftest),
    CFG_ROW_BOOT_LOG(CFG_HELP_BOOT_LOG, &g_cfg.boot_log),
    CFG_ROW_LOG_JNI(CFG_HELP_LOG_JNI, &g_cfg.log_jni),
    {"debug", "log_touches", "false",
     "Write every touch and cursor tap (with its position) to debug.log: how to read the\n"
     "# positions of the game's on-screen controls.",
     CFG_BOOL, NULL, &g_cfg.log_touch, 0, 0, 0, 0},
    {"debug", "screenshot_button", "none",
     "A Switch button that saves the next frame as capture-NNN.bmp in the game folder (none: off).",
     CFG_TEXT, NULL, t_capture, 0, 0, sizeof t_capture, 0},
};

#define NROWS CFG_COUNT(k_opts)

/* Defaults an earlier build wrote, moved to this build's. The engine applies a
 * row only to a file of an older format whose value still holds `from` -- as
 * written, or as the same two numbers -- so anything the player has edited is
 * left alone, while a config.ini that was never touched gets this build's
 * positions instead of pressing where the game's buttons were guessed to be. */
static const CfgMigrate k_migrate[] = {
    /* format 3: the character is named after his skin, not "Player" */
    {"buttons", "player_object", "Player", "hick", 3},
    {"buttons", "pause_pos", "0.95, 0.08", "0.558, 0.083", 0},
    {"buttons", "weapon_pos", "0.10, 0.10", "0.089, 0.129", 0},
    {"buttons", "player_pos", "0.45, 0.62", "0.50, 0.34", 0},
    {"buttons", "player_offset", "0.000, -0.030", "0.000, 0.000", 0},
    {"gamepad", "weapon", "X", "ZL, X", 0},
};

static const struct { const char *name; uint64_t bit; } k_names[] = {
    {"a", HidNpadButton_A},         {"b", HidNpadButton_B},          {"x", HidNpadButton_X},
    {"y", HidNpadButton_Y},         {"l", HidNpadButton_L},          {"r", HidNpadButton_R},
    {"zl", HidNpadButton_ZL},       {"zr", HidNpadButton_ZR},        {"plus", HidNpadButton_Plus},
    {"+", HidNpadButton_Plus},      {"minus", HidNpadButton_Minus},  {"-", HidNpadButton_Minus},
    {"up", HidNpadButton_Up},       {"down", HidNpadButton_Down},    {"left", HidNpadButton_Left},
    {"right", HidNpadButton_Right}, {"dup", HidNpadButton_Up},       {"ddown", HidNpadButton_Down},
    {"dleft", HidNpadButton_Left},  {"dright", HidNpadButton_Right}, {"lstick", HidNpadButton_StickL},
    {"stickl", HidNpadButton_StickL}, {"l3", HidNpadButton_StickL},  {"rstick", HidNpadButton_StickR},
    {"stickr", HidNpadButton_StickR}, {"r3", HidNpadButton_StickR},
    {"lstickleft", HidNpadButton_StickLLeft},   {"lstickright", HidNpadButton_StickLRight},
    {"lstickup", HidNpadButton_StickLUp},       {"lstickdown", HidNpadButton_StickLDown},
    {"rstickleft", HidNpadButton_StickRLeft},   {"rstickright", HidNpadButton_StickRRight},
    {"rstickup", HidNpadButton_StickRUp},       {"rstickdown", HidNpadButton_StickRDown},
};

/* "Y, ZL" -> bits. An unknown word is logged and skipped. */
static uint64_t parse_buttons(const char *what, const char *text) {
  uint64_t bits = 0;
  char buf[96];
  snprintf(buf, sizeof buf, "%s", text ? text : "");
  for (char *save = NULL, *tok = strtok_r(buf, ",; \t", &save); tok; tok = strtok_r(NULL, ",; \t", &save)) {
    if (!strcasecmp(tok, "none") || !strcasecmp(tok, "off"))
      continue;
    int ok = 0;
    for (unsigned i = 0; i < sizeof k_names / sizeof k_names[0]; i++)
      if (!strcasecmp(tok, k_names[i].name)) {
        bits |= k_names[i].bit;
        ok = 1;
        break;
      }
    if (!ok)
      debugPrintf("[config] %s: \"%s\" is not a Switch button (A B X Y L R ZL ZR Plus Minus Up Down Left Right LStick RStick): ignored\n",
                  what, tok);
  }
  return bits;
}

static const char *const k_tg_names[TG_COUNT] = {"left", "right", "red", "green", "pause"};

const char *dcr_target_name(int t) { return t >= 0 && t < TG_COUNT ? k_tg_names[t] : "?"; }

/* "0.07, 0.86" -> x, y (fractions of the screen); false on anything else */
static int parse_pos(const char *text, float *x, float *y) {
  float a, b;
  if (!text || sscanf(text, " %f , %f", &a, &b) != 2 || a < 0.0f || a > 1.0f || b < 0.0f || b > 1.0f)
    return 0;
  *x = a;
  *y = b;
  return 1;
}

/* the same, for an offset: either sign, up to half the screen either way */
static int parse_off(const char *text, float *x, float *y) {
  float a, b;
  if (!text || sscanf(text, " %f , %f", &a, &b) != 2 || a < -0.5f || a > 0.5f || b < -0.5f || b > 0.5f)
    return 0;
  *x = a;
  *y = b;
  return 1;
}

/* Learn mode: a position found by touch, used now and kept in the config
 * (written to config.ini by rt_config_save, after the last one) */
void dcr_config_set_target(int t, float x, float y) {
  if (t < 0 || t >= TG_COUNT)
    return;
  char key[24], val[32];
  snprintf(key, sizeof key, "%s_pos", k_tg_names[t]);
  snprintf(val, sizeof val, "%.3f, %.3f", x, y);
  g_cfg.tg_x[t] = x;
  g_cfg.tg_y[t] = y;
  rt_config_set("buttons", key, val);
}

static void apply(void) {
  const RtConfig *rt = rt_config();
  g_cfg.res_w = rt->res_w;
  g_cfg.res_h = rt->res_h;
  const char *lang = rt_config_get("game", "language");
  g_cfg.locale[0] = 0;
  if (lang && strcasecmp(lang, "auto"))
    snprintf(g_cfg.locale, sizeof g_cfg.locale, "%s", lang);

  /* the on-screen buttons: their Switch buttons and their positions */
  static const float def_x[TG_COUNT] = {0.07f, 0.20f, 0.80f, 0.92f, 0.558f};
  static const float def_y[TG_COUNT] = {0.86f, 0.86f, 0.86f, 0.86f, 0.083f};
  for (int t = 0; t < TG_COUNT; t++) {
    char what[40], key[24];
    snprintf(what, sizeof what, "[gamepad] %s", k_tg_names[t]);
    g_cfg.tg_map[t] = parse_buttons(what, rt_config_get("gamepad", k_tg_names[t]));
    snprintf(key, sizeof key, "%s_pos", k_tg_names[t]);
    if (!parse_pos(rt_config_get("buttons", key), &g_cfg.tg_x[t], &g_cfg.tg_y[t])) {
      debugPrintf("[config] [buttons] %s: not \"x, y\" between 0 and 1: using %.2f, %.2f\n", key, def_x[t], def_y[t]);
      g_cfg.tg_x[t] = def_x[t];
      g_cfg.tg_y[t] = def_y[t];
    }
  }
  /* the chord: every button listed must be held */
  g_cfg.learn_chord = parse_buttons("[buttons] learn", rt_config_get("buttons", "learn"));

  /* the touch that follows the player character */
  g_cfg.tap_player = parse_buttons("[gamepad] tap_player", rt_config_get("gamepad", "tap_player"));
  const char *pobj = rt_config_get("buttons", "player_object");
  snprintf(g_cfg.player_object, sizeof g_cfg.player_object, "%s", pobj && pobj[0] ? pobj : "hick");
  if (!parse_pos(rt_config_get("buttons", "player_pos"), &g_cfg.player_x, &g_cfg.player_y)) {
    debugPrintf("[config] [buttons] player_pos: not \"x, y\" between 0 and 1: using 0.50, 0.34\n");
    g_cfg.player_x = 0.50f;
    g_cfg.player_y = 0.34f;
  }
  if (!parse_off(rt_config_get("buttons", "player_offset"), &g_cfg.player_off_x, &g_cfg.player_off_y)) {
    debugPrintf("[config] [buttons] player_offset: not \"x, y\" between -0.5 and 0.5: using 0.000, 0.000\n");
    g_cfg.player_off_x = 0.0f;
    g_cfg.player_off_y = 0.0f;
  }

  /* the character select on the title screen */
  g_cfg.char_left = parse_buttons("[gamepad] character_left", rt_config_get("gamepad", "character_left"));
  g_cfg.char_right = parse_buttons("[gamepad] character_right", rt_config_get("gamepad", "character_right"));

  /* the title screen's main menu */
  g_cfg.menu_up = parse_buttons("[gamepad] menu_up", rt_config_get("gamepad", "menu_up"));
  g_cfg.menu_down = parse_buttons("[gamepad] menu_down", rt_config_get("gamepad", "menu_down"));
  g_cfg.menu_ok = parse_buttons("[gamepad] menu_ok", rt_config_get("gamepad", "menu_ok"));

  /* the touch on the weapon button */
  g_cfg.tap_weapon = parse_buttons("[gamepad] weapon", rt_config_get("gamepad", "weapon"));
  if (!parse_pos(rt_config_get("buttons", "weapon_pos"), &g_cfg.weapon_x, &g_cfg.weapon_y)) {
    debugPrintf("[config] [buttons] weapon_pos: not \"x, y\" between 0 and 1: using 0.089, 0.129\n");
    g_cfg.weapon_x = 0.089f;
    g_cfg.weapon_y = 0.129f;
  }

  g_cfg.mouse_tap = parse_buttons("[mouse] tap", rt_config_get("mouse", "tap"));
  g_cfg.capture_btn = parse_buttons("[debug] screenshot_button", rt_config_get("debug", "screenshot_button"));
  const char *st = rt_config_get("mouse", "stick");
  g_cfg.mouse_stick = st && !strcasecmp(st, "left") ? 1 : 0;
  debugPrintf("[config] language %s; %dx%d; touch %s; CPU boost %s; mouse %s (%s stick)\n",
              g_cfg.locale[0] ? g_cfg.locale : "auto", g_cfg.res_w, g_cfg.res_h, g_cfg.touch ? "on" : "off",
              g_cfg.boost ? "on" : "off", g_cfg.mouse ? "on" : "off", g_cfg.mouse_stick ? "left" : "right");
  for (int t = 0; t < TG_COUNT; t++)
    debugPrintf("[config] %-5s button at %.3f, %.3f; Switch buttons %llx\n", k_tg_names[t], g_cfg.tg_x[t], g_cfg.tg_y[t],
                (unsigned long long)g_cfg.tg_map[t]);
  debugPrintf("[config] player tap: Switch buttons %llx; tracking %s (object \"%s\", else %.3f, %.3f; offset %.3f, %.3f)\n",
              (unsigned long long)g_cfg.tap_player, g_cfg.track_player ? "on" : "off", g_cfg.player_object,
              g_cfg.player_x, g_cfg.player_y, g_cfg.player_off_x, g_cfg.player_off_y);
  debugPrintf("[config] tap doors/vehicles in reach: %s\n", g_cfg.tap_objects ? "on" : "off");
  debugPrintf("[config] weapon tap: Switch buttons %llx at %.3f, %.3f\n",
              (unsigned long long)g_cfg.tap_weapon, g_cfg.weapon_x, g_cfg.weapon_y);
  debugPrintf("[config] character select (title screen): additional left %llx, right %llx (left/right do it too)\n",
              (unsigned long long)g_cfg.char_left, (unsigned long long)g_cfg.char_right);
  debugPrintf("[config] main menu (title screen): up %llx, down %llx, confirm %llx\n",
              (unsigned long long)g_cfg.menu_up, (unsigned long long)g_cfg.menu_down,
              (unsigned long long)g_cfg.menu_ok);
}

static const CfgTable k_table = {
    .opts = k_opts,
    .nopts = NROWS,
    .migrate = k_migrate,
    .nmigrate = CFG_COUNT(k_migrate),
    .version = 3,
    .apply = apply,
};

void dcr_config_load(void) { rt_config_load(&k_table); }
