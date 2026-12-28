#include "util.h"

#include <stdio.h>
#include <string.h>

/* GUID_SysMouse / GUID_SysKeyboard from the DirectX SDK; the log prints raw GUIDs too, so a wrong value shows up. [VERIFY] */
static const sote_guid GUID_SYS_MOUSE = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
static const sote_guid GUID_SYS_KEYBOARD = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};

int sote_format_guid(const sote_guid *g, char *out, size_t out_len) {
    if (!g || !out || out_len < 39) {
        return -1;
    }
    snprintf(out, out_len, "{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
             (unsigned)g->d1, g->d2, g->d3, g->d4[0], g->d4[1], g->d4[2], g->d4[3],
             g->d4[4], g->d4[5], g->d4[6], g->d4[7]);
    return 0;
}

sote_device_kind sote_classify_device(const sote_guid *g) {
    if (!g) {
        return DEV_OTHER;
    }
    if (memcmp(g, &GUID_SYS_MOUSE, sizeof *g) == 0) {
        return DEV_MOUSE;
    }
    if (memcmp(g, &GUID_SYS_KEYBOARD, sizeof *g) == 0) {
        return DEV_KEYBOARD;
    }
    return DEV_OTHER;
}

const char *sote_device_name(sote_device_kind kind) {
    switch (kind) {
    case DEV_MOUSE:
        return "mouse";
    case DEV_KEYBOARD:
        return "keyboard";
    default:
        return "other";
    }
}

int sote_should_log(unsigned long call_count) {
    return call_count >= 1 && (call_count <= 20 || call_count % 500 == 0);
}

enum { MOUSE_STATE_Y = 1, MOUSE_OFS_Y = 4, OBJECT_DATA_MIN_SIZE = 16 };

int32_t sote_drop_mouse_y_state(void *state, uint32_t size) {
    if (!state || size < (MOUSE_STATE_Y + 1) * sizeof(int32_t)) {
        return 0;
    }
    int32_t *axes = (int32_t *)state;
    int32_t old = axes[MOUSE_STATE_Y];
    axes[MOUSE_STATE_Y] = 0;
    return old;
}

uint32_t sote_drop_mouse_y_events(void *items, uint32_t item_size, uint32_t count) {
    if (!items || item_size < OBJECT_DATA_MIN_SIZE) {
        return 0;
    }
    uint32_t zeroed = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t *item = (uint32_t *)((uint8_t *)items + (size_t)i * item_size);
        if (item[0] == MOUSE_OFS_Y) {
            item[1] = 0;
            zeroed++;
        }
    }
    return zeroed;
}
