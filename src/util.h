#ifndef SOTE_UTIL_H
#define SOTE_UTIL_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t d1;
    uint16_t d2;
    uint16_t d3;
    uint8_t d4[8];
} sote_guid;

typedef enum { DEV_OTHER = 0, DEV_MOUSE, DEV_KEYBOARD } sote_device_kind;

/* Writes "{XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}" into out; needs 39 bytes. Returns 0, or -1 if out is too small. */
int sote_format_guid(const sote_guid *g, char *out, size_t out_len);

sote_device_kind sote_classify_device(const sote_guid *g);

const char *sote_device_name(sote_device_kind kind);

/* Log the first 20 calls of a kind, then every 500th, so per-frame calls don't flood the log. */
int sote_should_log(unsigned long call_count);

/* Zeroes lY in a DIMOUSESTATE buffer. Returns the old value, or 0 if size is too small to hold lY. */
int32_t sote_drop_mouse_y_state(void *state, uint32_t size);

/* Parses a key name, A-Z, 0-9 or SPACE (case ignored), into its Windows virtual-key code. Anything else returns fallback. */
int sote_parse_key(const char *text, int fallback);

/* Parses a hex address like "0x766D4C" (prefix required, case ignored). Anything else returns fallback. */
uint32_t sote_parse_address(const char *text, uint32_t fallback);

/* WASD rewrite state. A press is only rewritten during on-foot play, and its release always matches the press. */
typedef struct {
    uint8_t translated[256];
    uint8_t strafe_held; /* bit 0: A held, bit 1: D held */
    uint8_t activate_tap; /* E pressed: tap A (activate) on the next key read; the caller clears it once sent */
    uint8_t weapon_tap;   /* R pressed: tap W (weapon change); the caller queues it and clears this */
    uint8_t walk_direct;  /* W/S/A/D move through a code patch, so their presses send no arrows (arrows tilt the aim) */
} sote_key_state;

typedef struct {
    uint32_t dik;
    int down;
} sote_key_event;

/* Turns one DirectInput key event into the events the game should see; writes up to 3 into out and returns how many.
   During on-foot play: W/S become the up/down arrows; A/D become the game's strafe key (A) held plus the
   left/right arrow; E becomes a tap of A (activate); R becomes a tap of W (weapon change). Other keys, and W/A/S/D/E/R outside on-foot play, pass through unchanged. */
int sote_translate_key(sote_key_state *st, uint32_t dik, int down, int on_foot, sote_key_event out[3]);

/* What the game currently sees (or should see) of the strafe key A and the left/right arrows. */
typedef struct {
    uint8_t a, left, right;
} sote_strafe_keys;

/* What the game should see of A and the arrows for the held A/D keys and a pending activate tap. */
sote_strafe_keys sote_strafe_target(uint8_t strafe_held, uint8_t activate_tap);

/* Emits the events that move visible to target and updates visible; writes up to 3 into out, returns how many.
   Presses go A first, then the arrow; releases go arrow first, then A, so an arrow alone never turns Dash. */
int sote_strafe_reconcile(sote_strafe_keys *visible, sote_strafe_keys target, sote_key_event out[3]);

/* Mouse wheel to weapon change (the game's W). Taps are queued from mouse reads and sent on keyboard reads:
   W down on one read, W up on the next, so the game sees each press. */
#define SOTE_WHEEL_MAX_TAPS 3
typedef struct {
    uint8_t pending; /* taps not yet sent, at most SOTE_WHEEL_MAX_TAPS */
    uint8_t down;    /* W down was sent and its release is due */
} sote_wheel;

/* Queues one tap per wheel notch (120 units; any smaller nonzero movement counts as one), either direction. */
void sote_wheel_add(sote_wheel *w, int32_t wheel_delta);

/* Writes the next W event, if any, into out and returns 1; returns 0 when there's nothing to send. */
int sote_wheel_next(sote_wheel *w, sote_key_event *out);

/* Scales one mouse axis by scale, carrying the fraction in *remainder so slow movement isn't lost.
   A non-finite or non-positive scale, or a NULL remainder, returns raw unchanged. */
long sote_scale_axis(long raw, float scale, float *remainder);

/* Parses turn_speed: a finite number above 0 and at most SOTE_TURN_SPEED_MAX, else fallback. */
#define SOTE_TURN_SPEED_MAX 10.0f
float sote_parse_turn_speed(const char *text, float fallback);

/* One change to the game's movement code (docs/how-it-works.md#walking-while-aiming). */
typedef struct {
    uint32_t addr;
    uint8_t expect[6];
    uint8_t len;
    uint8_t patch[6];
    uint8_t patch_len; /* 0: the last 4 bytes become the address of a mod value (see target) */
    uint8_t target;    /* SOTE_WALK_Y, SOTE_WALK_X or SOTE_TURN_X, for patch_len 0 */
} sote_code_patch;

enum { SOTE_WALK_Y, SOTE_WALK_X, SOTE_TURN_X, SOTE_WALK_VALUES };

extern const sote_code_patch sote_move_patches[];
extern const size_t sote_move_patch_count;

/* The bytes a site should hold once patched; operand is the address for patch_len 0 sites.
   Returns how many bytes were written to out, or 0 if the entry is malformed. */
int sote_patch_bytes(const sote_code_patch *p, uint32_t operand, uint8_t out[6]);

/* Forward/back value the game reads instead of the stick: W and S, scaled to the original keyboard speed. */
float sote_walk_y(int w, int s);

/* Sideways value: A/D strafe at the original keyboard speed; otherwise aim_turn while aiming, else the real stick. */
float sote_walk_x(int a, int d, float aim_turn, float stick_x);

/* Turn value: aim_turn while aiming, else the real stick. A/D stay out of it: a strafe push read as a turn breaks
   turning while strafing. */
float sote_turn_x(float aim_turn, float stick_x);

/* Body turn while aiming, from horizontal mouse movement, clamped to -1..1. */
float sote_aim_turn(long mouse_x, float scale, float turn_speed);

enum { SOTE_AIM_HOLD, SOTE_AIM_TOGGLE, SOTE_AIM_ALWAYS };

/* Parses "hold", "toggle" or "always" (case ignored). Anything else returns fallback. */
int sote_parse_aim_mode(const char *text, int fallback);

/* Aim key state for toggle and always modes, where the mod holds the game's aim key itself. */
typedef struct {
    uint8_t mode;
    uint8_t toggled;
    uint8_t visible;     /* the game was sent a press it hasn't been sent the release of */
    uint8_t passthrough; /* a press made off foot went to the game as is; its release must too */
    uint8_t swallowed;   /* a press made on foot was kept from the game; its release must be too */
} sote_aim;

/* Handles a physical aim key event. Returns 1 if the event should reach the game unchanged. */
int sote_aim_key(sote_aim *a, int down, int on_foot);

/* Brings what the game sees of the aim key in line with the mode; writes at most one event and returns how many. */
int sote_aim_reconcile(sote_aim *a, int on_foot, uint32_t dik, sote_key_event out[1]);

/* Aim key <-> right click swap during on-foot play. */
typedef struct {
    uint8_t key_held;   /* the aim key is down on foot, so the game sees right click */
    uint8_t right_was;  /* right button at the last poll */
    uint8_t aim_sent;   /* hold mode: the game was sent an aim key press for right click */
    uint8_t right_real; /* real right button, from buffered mouse events */
    uint8_t right_sent; /* right button as last sent in buffered mouse events */
} sote_swap;

/* Handles a physical aim key event. Returns 1 if it should reach the game unchanged (off foot). */
int sote_swap_key(sote_swap *s, int down, int on_foot);

/* The right button byte the game should see: the aim key's state on foot, the real one otherwise. */
uint8_t sote_swap_right_button(const sote_swap *s, uint8_t raw, int on_foot);

/* Polls the right button: returns 1 for a press, -1 for a release, 0 for no change. */
int sote_swap_right_edge(sote_swap *s, int right_now);

/* Buffered mouse right button: real events only update right_real (the caller drops them). Returns 1 and sets
   *down when the game should get an event: the aim key's state on foot, the real button otherwise. */
int sote_swap_right_reconcile(sote_swap *s, int on_foot, int *down);

/* Hold mode: aim key held for the game while right click is held on foot; writes at most one event. */
int sote_swap_hold_reconcile(sote_swap *s, int right_now, int on_foot, uint32_t dik, sote_key_event out[1]);

/* True during on-foot play: the mode reads its on-foot value and the level kind reads its on-foot value. */
int sote_on_foot(long mode, long mode_on_foot, long level, long level_on_foot);

/* Wraps an angle in degrees into [-180, 180). NaN and infinity come back unchanged. */
float sote_wrap_degrees(float deg);

/* Turns a heading in [0, 360] by mouse X (right lowers it), wrapped into [0, 360). Returns NaN if heading
   isn't a finite value in that range, so the caller leaves it alone. */
float sote_turn_heading(float heading, long mouse_x, float scale);

/* Leveling the aim look after aim off. */
typedef struct {
    uint8_t was_aiming;
    uint8_t frames; /* frames left to keep leveling */
} sote_level;

#define SOTE_LEVEL_FRAMES 30

/* Call once per frame. Returns 1 when the look should be zeroed: from the frame aim turns off until the game's
   own aim bit has cleared (it can lag a frame), at most SOTE_LEVEL_FRAMES frames. */
int sote_level_step(sote_level *l, int aiming, int game_aim);

/* base + offset, or 0 if base is 0 or the sum wraps past 4 GB. */
uint32_t sote_field_address(uint32_t base, uint32_t offset);

/* Parses a decimal number like "0.15" or "-2". Anything else (empty, junk, trailing text) returns fallback. */
float sote_parse_float(const char *text, float fallback);

#endif
