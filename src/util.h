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

/* Parses a single key name, A-Z or 0-9 (case ignored), into its Windows virtual-key code. Anything else returns fallback. */
int sote_parse_key(const char *text, int fallback);

/* Parses a hex address like "0x766D4C" (prefix required, case ignored). Anything else returns fallback. */
uint32_t sote_parse_address(const char *text, uint32_t fallback);

/* WASD rewrite state. A press is only rewritten during on-foot play, and its release always matches the press. */
typedef struct {
    uint8_t translated[256];
    uint8_t strafe_held; /* bit 0: A held, bit 1: D held */
} sote_key_state;

typedef struct {
    uint32_t dik;
    int down;
} sote_key_event;

/* Turns one DirectInput key event into the events the game should see; writes up to 3 into out and returns how many.
   During on-foot play: W/S become the up/down arrows; A/D become the game's strafe key (A) held plus the
   left/right arrow. Other keys, and W/A/S/D outside on-foot play, pass through unchanged. */
int sote_translate_key(sote_key_state *st, uint32_t dik, int down, int on_foot, sote_key_event out[3]);

/* What the game currently sees (or should see) of the strafe key A and the left/right arrows. */
typedef struct {
    uint8_t a, left, right;
} sote_strafe_keys;

/* What the game should see this frame: the held A/D keys, or nothing on a turn frame (A released, so mouse X turns). */
sote_strafe_keys sote_strafe_target(uint8_t strafe_held, int turn_frame);

/* Emits the events that move visible to target and updates visible; writes up to 3 into out, returns how many.
   Presses go A first, then the arrow; releases go arrow first, then A, so an arrow alone never turns Dash. */
int sote_strafe_reconcile(sote_strafe_keys *visible, sote_strafe_keys target, sote_key_event out[3]);

#endif
