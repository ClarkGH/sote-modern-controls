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

/* Maps the DirectInput scan code of W/A/S/D to the up/left/down/right arrow scan code. Returns 0 for any other key. */
uint32_t sote_wasd_to_dik_arrow(uint32_t dik);

#endif
