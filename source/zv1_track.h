/* zv1_track.h -- where the player character is on the screen (zv1_track.c).
 *
 * Read from the game's own Mono runtime, so the port can put a touch on the
 * character (the top of it, centred) and move the touch with it. View pixels,
 * top-left origin: the space dcr_input.c injects touches in. MIT. */
#ifndef ZV1_TRACK_H
#define ZV1_TRACK_H

/* Where a touch on the player character goes, in view pixels: the top centre of
 * him normally, or the middle of a house's doorway or of a vehicle he is close
 * enough for the game to let him into ([buttons] tap_objects; the game's own
 * reach: under 1.5 from a house's DoorMarker, under 1.8 from a vehicle). 1 when
 * it is known (the character exists and the game's camera projected it, or the
 * place it had a moment ago while the level is changing); 0 otherwise, and the
 * caller uses its own fallback. Re-read every frame, so the answer follows him;
 * called only while the [gamepad] tap_player button is held. */
int zv1_track_player(float *x, float *y);

/* 1 when the game says the character is inside a house or in a vehicle. The
 * game reads any touch on a control while inside as "leave the house" (it
 * plays the door again), so the input lets go of its touch then. Updated by
 * zv1_track_player, so read it after calling that. */
int zv1_track_inside(void);

/* Find the game's player object now, whether or not the button is held: call it
 * once a second from the frame loop, so the first press of the tap button has
 * somewhere to go instead of the fixed [buttons] player_pos. Does nothing once
 * the classes and the object are bound. */
void zv1_track_warmup(void);

/* What the last place that worked was worked out from, for debug.log: "the box
 * its animation draws", "the head of its rig", or "its own place, raised a
 * character's height". Empty before the first read. */
const char *zv1_track_anchor(void);

/* Forget the character (it is looked up again on the next call). */
void zv1_track_reset(void);

/* The title screen's character select (what "New Game" opens), which has no
 * arrows or keys of its own: its seven characters are chosen by tapping them.
 * 1 while that screen is up (the game's own state for it), so the input can put
 * left/right to choosing a character instead of pressing the walk buttons,
 * which do nothing there. */
int zv1_charsel_active(void);

/* Where to tap to pick the character next to the chosen one, in view pixels:
 * dir -1 is the one to the left, +1 the one to the right. 0 at the first or the
 * last character (there is nothing further that way) and when the screen, the
 * game's list of models or its camera cannot be read. */
int zv1_charsel_step(int dir, float *x, float *y);

/* The game's own menus, which have no cursor and read no keys: the title
 * screen's main menu (New Game, Resume, Options, How to Play), its options
 * screen (Controls, Difficulty, Lives, Music, Sound, Back), the level select
 * the character select opens (< number > and Go) and the pause screen (Resume,
 * Quit). Each is chosen by tapping its buttons, so the input puts up/down,
 * left/right and confirm to it instead of pressing the in-game buttons, which
 * do nothing there (left/right on the pause screen, whose two buttons are a
 * row). 0 when none of them is up. */
enum { ZV1_NAV_NONE, ZV1_NAV_MAIN, ZV1_NAV_OPTIONS, ZV1_NAV_LEVEL, ZV1_NAV_PAUSE };

/* Which of them is up (a ZV1_NAV_* value, 0 for none), from the game's own
 * state: the title screen's `timer` (20, 50 and 23) or Playercontrol.paused. */
int zv1_nav_screen(void);

/* Move the screen's cursor one button up (dir -1) or down (+1), wrapping round
 * at the ends; on the main menu the game's own glow (buttonLightA..D) marks the
 * chosen button. The main menu and the options screen only: their buttons stand
 * in a column (the level select has no cursor, and the pause screen's two stand
 * side by side, so it is zv1_nav_side there). 0 when no such screen is up. */
int zv1_nav_step(int dir);

/* Move it sideways: left (dir -1) or right (+1). Only the buttons that have a
 * neighbour beside them are stepped round, wrapping at each end -- the options
 * screen's music toggle, sound toggle and Back (so this is also how Back is
 * reached from the toggles), and the pause screen's two buttons. Which of them
 * is left of which is read from where the screen draws them, not assumed. 1
 * when the cursor moved. */
int zv1_nav_side(int dir);

/* Where to tap for the level select's own arrows, in view pixels: dir -1 for
 * the one on the left, +1 for the one on the right. The game steps the level
 * itself (1, 5, 10, 15 ...) when its arrow is tapped. 0 when that screen is not
 * up or the arrow or the camera cannot be read. */
int zv1_nav_arrow(int dir, float *x, float *y);

/* Where to tap to press the chosen button, in view pixels: the middle of the
 * collider it carries, which is what the game's own touch ray takes. The
 * options screen's Back is the one exception: the game draws its back bar in
 * the corner of the frame, not where the bar's object projects, so its point is
 * that corner -- the middle of the bar, a fixed fraction of the 16:9 frame. The
 * bar itself is found by its place in the title screen's hierarchy as well as
 * by name, because the level's own objects carry names like that too. 0 when no
 * such screen is up or the button or the screen's camera cannot be read. */
int zv1_nav_tap(float *x, float *y);

/* Where the arrow that marks the chosen button goes, in view pixels: just left
 * of it, at its height. 0 for the main menu (its cursor is the game's glow)
 * and when no such screen is up. The arrow is drawn by zv1_cursor.c. */
int zv1_nav_cursor(float *x, float *y);

/* The game object of the chosen button ("newGameButton", "difficultyButton",
 * "resume" ...), for debug.log. */
const char *zv1_nav_selected(void);

#endif /* ZV1_TRACK_H */
