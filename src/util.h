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

/* Zeroes the data of every Y-axis event (dwOfs 4) in a DIDEVICEOBJECTDATA array.
   Events are zeroed, not removed, so the count the game was told stays true. Returns how many were zeroed. */
uint32_t sote_drop_mouse_y_events(void *items, uint32_t item_size, uint32_t count);

#endif
