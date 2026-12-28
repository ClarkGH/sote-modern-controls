#include "util.h"

#include <ctype.h>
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

enum { MOUSE_STATE_Y = 1 };

int32_t sote_drop_mouse_y_state(void *state, uint32_t size) {
    if (!state || size < (MOUSE_STATE_Y + 1) * sizeof(int32_t)) {
        return 0;
    }
    int32_t *axes = (int32_t *)state;
    int32_t old = axes[MOUSE_STATE_Y];
    axes[MOUSE_STATE_Y] = 0;
    return old;
}

/* Windows virtual-key codes for letters and digits equal their uppercase ASCII codes. */
int sote_parse_key(const char *text, int fallback) {
    if (!text || !text[0] || text[1]) {
        return fallback;
    }
    int c = toupper((unsigned char)text[0]);
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
        return c;
    }
    return fallback;
}

uint32_t sote_parse_address(const char *text, uint32_t fallback) {
    if (!text || text[0] != '0' || (text[1] != 'x' && text[1] != 'X') || !text[2]) {
        return fallback;
    }
    uint32_t value = 0;
    for (const char *p = text + 2; *p; p++) {
        int c = tolower((unsigned char)*p);
        int digit = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1;
        if (digit < 0 || value > 0x0FFFFFFFu) {
            return fallback;
        }
        value = (value << 4) | (uint32_t)digit;
    }
    return value;
}


/* DirectInput scan codes (DIK_*): W 0x11, A 0x1E, S 0x1F, D 0x20; arrows Up 0xC8, Left 0xCB, Down 0xD0, Right 0xCD. */
uint32_t sote_wasd_to_dik_arrow(uint32_t dik) {
    switch (dik) {
    case 0x11:
        return 0xC8;
    case 0x1E:
        return 0xCB;
    case 0x1F:
        return 0xD0;
    case 0x20:
        return 0xCD;
    default:
        return 0;
    }
}
