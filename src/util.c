#include "util.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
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
    if (!text || !text[0]) {
        return fallback;
    }
    static const char space[] = "SPACE";
    size_t i = 0;
    while (text[i] && i < sizeof space - 1 && toupper((unsigned char)text[i]) == space[i]) {
        i++;
    }
    if (i == sizeof space - 1 && !text[i]) {
        return 0x20; /* VK_SPACE */
    }
    if (text[1]) {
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


/* DirectInput scan codes (DIK_*). */
enum { DIK_W = 0x11, DIK_E = 0x12, DIK_R = 0x13, DIK_A = 0x1E, DIK_S = 0x1F, DIK_D = 0x20, DIK_UP = 0xC8, DIK_LEFT = 0xCB, DIK_RIGHT = 0xCD, DIK_DOWN = 0xD0 };

int sote_translate_key(sote_key_state *st, uint32_t dik, int down, int on_foot, sote_key_event out[3]) {
    dik &= 0xFF;
    int is_wasd = dik == DIK_W || dik == DIK_A || dik == DIK_S || dik == DIK_D || dik == DIK_E || dik == DIK_R;
    if (!st || !is_wasd) {
        out[0].dik = dik;
        out[0].down = down;
        return 1;
    }
    int translate = down ? on_foot : st->translated[dik];
    st->translated[dik] = (uint8_t)(down && translate);
    if (!translate) {
        out[0].dik = dik;
        out[0].down = down;
        return 1;
    }
    if (dik == DIK_W || dik == DIK_S) {
        /* Releases still send the arrow up, so a key pressed before walk_direct was set can't stick. */
        if (st->walk_direct && down) {
            return 0;
        }
        out[0].dik = dik == DIK_W ? DIK_UP : DIK_DOWN;
        out[0].down = down;
        return 1;
    }
    /* W is also the game's mouse-walk modifier, so R asks for a tap rather than holding it. */
    if (dik == DIK_R) {
        if (!down) {
            return 0;
        }
        st->weapon_tap = 1;
        out[0].dik = DIK_W;
        out[0].down = 1;
        return 1;
    }
    /* A is also the game's strafe modifier, so holding it while E is held would strafe: E only taps it. */
    if (dik == DIK_E) {
        if (!down) {
            return 0;
        }
        st->activate_tap = 1;
        out[0].dik = DIK_A;
        out[0].down = 1;
        return 1;
    }
    /* A is the game's strafe key: it stays held while either A or D is, and the arrow picks the direction. */
    uint8_t bit = dik == DIK_A ? 1 : 2;
    uint32_t arrow = dik == DIK_A ? DIK_LEFT : DIK_RIGHT;
    int n = 0;
    if (down) {
        if (st->strafe_held & bit) {
            return 0;
        }
        if (!st->strafe_held) {
            out[n].dik = DIK_A;
            out[n++].down = 1;
        }
        st->strafe_held |= bit;
        if (!st->walk_direct) {
            out[n].dik = arrow;
            out[n++].down = 1;
        }
    } else {
        out[n].dik = arrow;
        out[n++].down = 0;
        st->strafe_held &= (uint8_t)~bit;
        if (!st->strafe_held) {
            out[n].dik = DIK_A;
            out[n++].down = 0;
        }
    }
    return n;
}

sote_strafe_keys sote_strafe_target(uint8_t strafe_held, uint8_t activate_tap) {
    sote_strafe_keys t = {0, 0, 0};
    t.a = strafe_held != 0 || activate_tap != 0;
    t.left = (strafe_held & 1) != 0;
    t.right = (strafe_held & 2) != 0;
    return t;
}

int sote_strafe_reconcile(sote_strafe_keys *visible, sote_strafe_keys target, sote_key_event out[3]) {
    int n = 0;
    if (!visible) {
        return 0;
    }
    if (visible->left && !target.left) {
        out[n].dik = DIK_LEFT;
        out[n++].down = 0;
    }
    if (visible->right && !target.right) {
        out[n].dik = DIK_RIGHT;
        out[n++].down = 0;
    }
    if (visible->a != target.a) {
        out[n].dik = DIK_A;
        out[n++].down = target.a;
    }
    if (!visible->left && target.left) {
        out[n].dik = DIK_LEFT;
        out[n++].down = 1;
    }
    if (!visible->right && target.right) {
        out[n].dik = DIK_RIGHT;
        out[n++].down = 1;
    }
    *visible = target;
    return n;
}

void sote_wheel_add(sote_wheel *w, int32_t wheel_delta) {
    if (!w || wheel_delta == 0) {
        return;
    }
    int64_t mag = wheel_delta < 0 ? -(int64_t)wheel_delta : wheel_delta;
    int64_t notches = mag / 120 > 0 ? mag / 120 : 1;
    int64_t total = w->pending + notches;
    w->pending = (uint8_t)(total > SOTE_WHEEL_MAX_TAPS ? SOTE_WHEEL_MAX_TAPS : total);
}

int sote_wheel_next(sote_wheel *w, sote_key_event *out) {
    if (!w || !out) {
        return 0;
    }
    if (w->down) {
        w->down = 0;
        out->dik = DIK_W;
        out->down = 0;
        return 1;
    }
    if (w->pending) {
        w->pending--;
        w->down = 1;
        out->dik = DIK_W;
        out->down = 1;
        return 1;
    }
    return 0;
}

long sote_scale_axis(long raw, float scale, float *remainder) {
    if (!remainder || !isfinite(scale) || scale <= 0.0f) {
        return raw;
    }
    if (!isfinite(*remainder)) {
        *remainder = 0.0f;
    }
    float want = (float)raw * scale + *remainder;
    long out = (long)want; /* truncates toward zero, so the remainder keeps the sign of the movement */
    *remainder = want - (float)out;
    return out;
}

float sote_parse_turn_speed(const char *text, float fallback) {
    float v = sote_parse_float(text, fallback);
    return v > 0.0f && v <= SOTE_TURN_SPEED_MAX ? v : fallback;
}

int sote_on_foot(long mode, long mode_on_foot, long level, long level_on_foot) {
    return mode == mode_on_foot && level == level_on_foot;
}

float sote_wrap_degrees(float deg) {
    if (!isfinite(deg)) {
        return deg;
    }
    float w = fmodf(deg + 180.0f, 360.0f);
    if (w < 0) {
        w += 360.0f;
    }
    return w - 180.0f;
}

float sote_turn_heading(float heading, long mouse_x, float scale) {
    if (!isfinite(heading) || heading < 0.0f || heading > 360.0f) {
        return NAN;
    }
    float w = sote_wrap_degrees(heading - (float)mouse_x * scale);
    return w < 0.0f ? w + 360.0f : w;
}

float sote_parse_float(const char *text, float fallback) {
    if (!text || !text[0]) {
        return fallback;
    }
    char *end;
    float v = strtof(text, &end);
    if (end == text || *end != '\0' || !isfinite(v)) {
        return fallback;
    }
    return v;
}

int sote_parse_aim_mode(const char *text, int fallback) {
    static const char *const names[] = {"hold", "toggle", "always"};
    if (!text) {
        return fallback;
    }
    for (int m = 0; m < 3; m++) {
        size_t i = 0;
        while (text[i] && tolower((unsigned char)text[i]) == names[m][i]) {
            i++;
        }
        if (!text[i] && !names[m][i]) {
            return m;
        }
    }
    return fallback;
}

int sote_aim_key(sote_aim *a, int down, int on_foot) {
    if (!a || a->mode == SOTE_AIM_HOLD) {
        return 1;
    }
    if (!down) {
        if (a->passthrough) {
            a->passthrough = 0;
            return 1;
        }
        a->swallowed = 0;
        return 0;
    }
    if (a->passthrough || a->swallowed) {
        return a->passthrough; /* key repeat */
    }
    if (!on_foot) {
        a->passthrough = 1;
        return 1;
    }
    a->swallowed = 1;
    if (a->mode == SOTE_AIM_TOGGLE) {
        a->toggled = !a->toggled;
    }
    return 0;
}

int sote_aim_reconcile(sote_aim *a, int on_foot, uint32_t dik, sote_key_event out[1]) {
    if (!a || a->mode == SOTE_AIM_HOLD || a->passthrough) {
        return 0;
    }
    if (!on_foot) {
        a->toggled = 0;
    }
    uint8_t want = on_foot && (a->mode == SOTE_AIM_ALWAYS || a->toggled);
    if (want == a->visible) {
        return 0;
    }
    a->visible = want;
    out[0].dik = dik;
    out[0].down = want;
    return 1;
}

/* Stick reads (0x8A5C60 X, 0x8A5C64 Y) are pointed at mod values; jumps skip the game's "aiming roots Dash" tests. */
#define READ_Y(a, op) {a, {op}, sizeof((uint8_t[]){op}), {0}, 0, SOTE_WALK_Y}
#define READ_X(a, op) {a, {op}, sizeof((uint8_t[]){op}), {0}, 0, SOTE_WALK_X}
#define READ_TURN(a, op) {a, {op}, sizeof((uint8_t[]){op}), {0}, 0, SOTE_TURN_X}
#define MOV_Y 0xA1, 0x64, 0x5C, 0x8A, 0x00
#define FLD_Y 0xD9, 0x05, 0x64, 0x5C, 0x8A, 0x00
#define MOV_X 0xA1, 0x60, 0x5C, 0x8A, 0x00
#define FLD_X 0xD9, 0x05, 0x60, 0x5C, 0x8A, 0x00
#define NOP_JUMP(a, b1, b2) {a, {b1, b2}, 2, {0x90, 0x90}, 2, 0}

const sote_code_patch sote_move_patches[] = {
    READ_Y(0x448114, MOV_Y), READ_Y(0x448126, FLD_Y), READ_Y(0x448185, FLD_Y), READ_Y(0x4481EE, FLD_Y),
    READ_X(0x4480D9, MOV_X), READ_X(0x4480EB, FLD_X), READ_TURN(0x448241, FLD_X), READ_TURN(0x4482A4, FLD_X),
    READ_X(0x4482EF, FLD_X), READ_X(0x448335, FLD_X),
    NOP_JUMP(0x4481AD, 0x75, 0x09), NOP_JUMP(0x448209, 0x75, 0x09), NOP_JUMP(0x448364, 0x75, 0x09),
    NOP_JUMP(0x44825C, 0x75, 0x16), NOP_JUMP(0x4482BF, 0x75, 0x16),
    {0x448322, {0x74, 0x03}, 2, {0xEB, 0x03}, 2, 0},
};
const size_t sote_move_patch_count = sizeof sote_move_patches / sizeof sote_move_patches[0];

int sote_patch_bytes(const sote_code_patch *p, uint32_t operand, uint8_t out[6]) {
    if (!p || !out || p->len == 0 || p->len > 6) {
        return 0;
    }
    memcpy(out, p->expect, p->len);
    if (p->patch_len) {
        if (p->patch_len > p->len) {
            return 0;
        }
        memcpy(out, p->patch, p->patch_len);
    } else {
        if (p->len < 5) {
            return 0;
        }
        for (int i = 0; i < 4; i++) {
            out[p->len - 4 + i] = (uint8_t)(operand >> (8 * i));
        }
    }
    return p->len;
}

/* Game speed is min(1.7y^2, 1.7) forward and min(4x^3, 4) sideways; the arrow keys gave 1.0 and 1.6. */
float sote_walk_y(int w, int s) {
    return (float)((w != 0) - (s != 0)) * 0.767f;
}

float sote_walk_x(int a, int d, float aim_turn, float stick_x) {
    int dir = (d != 0) - (a != 0);
    if (dir) {
        return (float)dir * 0.7368f;
    }
    return aim_turn != 0.0f ? aim_turn : stick_x;
}

float sote_turn_x(float aim_turn, float stick_x) {
    return aim_turn != 0.0f ? aim_turn : stick_x;
}

float sote_aim_turn(long mouse_x, float scale, float turn_speed) {
    float t = (float)mouse_x * scale * turn_speed;
    if (!(t == t)) {
        return 0.0f;
    }
    return t > 1.0f ? 1.0f : t < -1.0f ? -1.0f : t;
}

uint32_t sote_field_address(uint32_t base, uint32_t offset) {
    if (base == 0 || offset > UINT32_MAX - base) {
        return 0;
    }
    return base + offset;
}

int sote_swap_key(sote_swap *s, int down, int on_foot) {
    if (!s) {
        return 1;
    }
    if (!on_foot) {
        s->key_held = 0;
        return 1;
    }
    s->key_held = (uint8_t)(down != 0);
    return 0;
}

uint8_t sote_swap_right_button(const sote_swap *s, uint8_t raw, int on_foot) {
    if (!s || !on_foot) {
        return raw;
    }
    return s->key_held ? 0x80 : 0;
}

int sote_swap_right_edge(sote_swap *s, int right_now) {
    if (!s) {
        return 0;
    }
    int now = right_now != 0;
    int edge = now == s->right_was ? 0 : (now ? 1 : -1);
    s->right_was = (uint8_t)now;
    return edge;
}

int sote_swap_hold_reconcile(sote_swap *s, int right_now, int on_foot, uint32_t dik, sote_key_event out[1]) {
    if (!s || !out) {
        return 0;
    }
    int want = on_foot && right_now;
    if (want == s->aim_sent) {
        return 0;
    }
    s->aim_sent = (uint8_t)want;
    out[0].dik = dik;
    out[0].down = (uint8_t)want;
    return 1;
}

int sote_swap_right_reconcile(sote_swap *s, int on_foot, int *down) {
    if (!s || !down) {
        return 0;
    }
    int want = on_foot ? s->key_held : s->right_real;
    if (want == s->right_sent) {
        return 0;
    }
    s->right_sent = (uint8_t)want;
    *down = want;
    return 1;
}

int sote_level_step(sote_level *l, int aiming, int game_aim) {
    if (!l) {
        return 0;
    }
    if (aiming) {
        l->was_aiming = 1;
        l->frames = 0;
        return 0;
    }
    if (l->was_aiming) {
        l->was_aiming = 0;
        l->frames = SOTE_LEVEL_FRAMES;
    }
    if (!l->frames) {
        return 0;
    }
    l->frames = game_aim ? (uint8_t)(l->frames - 1) : 0;
    return 1;
}
