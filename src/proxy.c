/* dinput.dll proxy for Shadows.exe: drops mouse Y during on-foot play unless the aim key is held,
   and maps WASD to the arrow keys. See docs/how-it-works.md. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "util.h"

typedef HRESULT(WINAPI *create_a_fn)(HINSTANCE, DWORD, void **, void *);

/* COM vtable slots from the DirectInput 3-5 interfaces; the order is fixed by the ABI. */
enum { DI_CREATE_DEVICE = 3 };
enum {
    DEV_QUERY_INTERFACE = 0,
    DEV_ACQUIRE = 7,
    DEV_GET_DEVICE_STATE = 9,
    DEV_GET_DEVICE_DATA = 10,
    DEV_SET_DATA_FORMAT = 11,
    DEV_SET_COOPERATIVE_LEVEL = 13,
    DEV_VTBL_SLOTS = 18
};

typedef struct {
    DWORD dwSize, dwObjSize, dwFlags, dwDataSize, dwNumObjs;
    void *rgodf;
} di_data_format;

typedef struct {
    DWORD dwOfs, dwData, dwTimeStamp, dwSequence;
} di_object_data;

typedef struct {
    void **vtbl;
    void *orig[DEV_VTBL_SLOTS];
} hooked_vtbl;

typedef struct {
    void *dev;
    sote_device_kind kind;
    unsigned long state_calls;
} tracked_device;

#define MAX_VTBLS 8
#define MAX_DEVICES 16

static HMODULE g_self, g_real;
static create_a_fn g_real_create_a;
static FILE *g_log;
static CRITICAL_SECTION g_lock;
static hooked_vtbl g_vtbls[MAX_VTBLS];
static tracked_device g_devices[MAX_DEVICES];
static void *g_orig_create_device;

static int g_aim_key = 0x20; /* Space: the Default control scheme's aim key */
static int g_wasd_enabled = 1;
static uint32_t g_gameplay_flag = 0x766D4C;
static LONG g_gameplay_value = 8;
/* The mode also reads 8 in some vehicle levels, menus included; this second value names the kind of level. */
static uint32_t g_level_flag = 0x766D38;
static LONG g_level_value = 12;

static sote_key_state g_key_state;
static sote_aim g_aim;
static uint32_t g_aim_dik = 0x39; /* the aim key's DirectInput scan code */
/* On foot, right click aims and the aim key does the game's right click. */
static sote_swap g_swap;
static int g_swap_enabled = 1;
#define MOUSE_RIGHT_BUTTON 13 /* byte offset in DIMOUSESTATE: three LONG axes, then buttons */
/* Weapon change is the game's W, which now walks; the mouse wheel sends it instead. */
static sote_wheel g_wheel;
/* Holding the strafe key makes the game's mouse strafe instead of turn, and Dash keeps his heading (degrees
   0..360; a right turn lowers it). It sits in the player object, which each level's data DLL places
   differently, so it's found through the game's pointer to that object every time. */
static uint32_t g_player_pointer = 0x8A5F8C;
static uint32_t g_heading_offset = 0x14;
static float g_strafe_turn_scale = 0.06f;
/* Multiplies mouse X during on-foot play, for normal turning and strafe turning alike. */
static float g_turn_speed = 1.0f;
/* The game's aim is inverted (mouse up aims down); 1 flips it while the aim key is held. */
static int g_invert_aim = 1;
static int g_free_aim = 1;
static float g_aim_turn_scale = 0.05f;

static void log_line(const char *fmt, ...) {
    if (!g_log) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    fprintf(g_log, "[%lu] ", (unsigned long)GetTickCount());
    vfprintf(g_log, fmt, ap);
    fputc('\n', g_log);
    fflush(g_log);
    va_end(ap);
}

/* Builds a path to a file next to this DLL. Returns 0, or -1 if it doesn't fit. */
static int path_next_to_dll(const char *name, char *out, size_t out_len) {
    DWORD n = GetModuleFileNameA(g_self, out, (DWORD)out_len);
    char *slash = (n && n < out_len) ? strrchr(out, '\\') : NULL;
    if (!slash || (size_t)(slash - out) + strlen(name) + 2 > out_len) {
        out[0] = '\0';
        return -1;
    }
    strcpy(slash + 1, name);
    return 0;
}

static void open_log(void) {
    char path[MAX_PATH];
    if (path_next_to_dll("sote-modern-controls.log", path, sizeof path) == 0) {
        g_log = fopen(path, "w");
    }
}

/* A missing INI or key keeps the defaults. */
static void load_config(void) {
    char path[MAX_PATH], value[32];
    if (path_next_to_dll("sote-modern-controls.ini", path, sizeof path) != 0) {
        log_line("config: could not build INI path, using defaults");
        return;
    }
    GetPrivateProfileStringA("mouse", "aim_key", "SPACE", value, sizeof value, path);
    g_aim_key = sote_parse_key(value, 0x20);
    UINT scan = MapVirtualKeyA((UINT)g_aim_key, MAPVK_VK_TO_VSC);
    g_aim_dik = scan ? scan : 0x39;
    GetPrivateProfileStringA("mouse", "aim_mode", "hold", value, sizeof value, path);
    g_aim.mode = (uint8_t)sote_parse_aim_mode(value, SOTE_AIM_HOLD);
    GetPrivateProfileStringA("mouse", "gameplay_flag", "0x766D4C", value, sizeof value, path);
    g_gameplay_flag = sote_parse_address(value, 0x766D4C);
    g_gameplay_value = (LONG)GetPrivateProfileIntA("mouse", "gameplay_value", 8, path);
    GetPrivateProfileStringA("mouse", "level_flag", "0x766D38", value, sizeof value, path);
    g_level_flag = sote_parse_address(value, 0x766D38);
    g_level_value = (LONG)GetPrivateProfileIntA("mouse", "level_value", 12, path);
    g_wasd_enabled = GetPrivateProfileIntA("keys", "wasd", 1, path) != 0;
    GetPrivateProfileStringA("mouse", "player_pointer", "0x8A5F8C", value, sizeof value, path);
    g_player_pointer = sote_parse_address(value, 0x8A5F8C);
    GetPrivateProfileStringA("mouse", "heading_offset", "0x14", value, sizeof value, path);
    g_heading_offset = sote_parse_address(value, 0x14);
    GetPrivateProfileStringA("mouse", "strafe_turn_scale", "0.06", value, sizeof value, path);
    g_strafe_turn_scale = sote_parse_float(value, 0.06f);
    g_invert_aim = GetPrivateProfileIntA("mouse", "invert_aim", 1, path) != 0;
    g_free_aim = GetPrivateProfileIntA("mouse", "free_aim", 1, path) != 0;
    g_swap_enabled = GetPrivateProfileIntA("mouse", "swap_aim_right_click", 1, path) != 0;
    GetPrivateProfileStringA("mouse", "aim_turn_scale", "0.05", value, sizeof value, path);
    g_aim_turn_scale = sote_parse_float(value, 0.05f);
    GetPrivateProfileStringA("mouse", "turn_speed", "1", value, sizeof value, path);
    g_turn_speed = sote_parse_turn_speed(value, 1.0f);
    log_line("config: aim_mode=%d aim_dik=0x%02lX swap_aim_right_click=%d free_aim=%d aim_turn_scale=%g",
             g_aim.mode, (unsigned long)g_aim_dik, g_swap_enabled, g_free_aim, (double)g_aim_turn_scale);
    log_line("config: aim_key=0x%02X gameplay_flag=0x%08lX gameplay_value=%ld level_flag=0x%08lX level_value=%ld "
             "wasd=%s player_pointer=0x%08lX heading_offset=0x%lX strafe_turn_scale=%g turn_speed=%g invert_aim=%d (from %s)",
             g_aim_key, (unsigned long)g_gameplay_flag, g_gameplay_value, (unsigned long)g_level_flag,
             g_level_value, g_wasd_enabled ? "on" : "off", (unsigned long)g_player_pointer, (unsigned long)g_heading_offset,
             (double)g_strafe_turn_scale, (double)g_turn_speed, g_invert_aim, path);
}

static hooked_vtbl *find_vtbl(void *obj) {
    void **vtbl = *(void ***)obj;
    for (int i = 0; i < MAX_VTBLS; i++) {
        if (g_vtbls[i].vtbl == vtbl) {
            return &g_vtbls[i];
        }
    }
    return NULL;
}

static tracked_device *find_device(void *dev) {
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (g_devices[i].dev == dev) {
            return &g_devices[i];
        }
    }
    return NULL;
}

static tracked_device *track_device(void *dev, sote_device_kind kind) {
    tracked_device *d = find_device(dev);
    if (d) {
        return d;
    }
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (!g_devices[i].dev) {
            g_devices[i].dev = dev;
            g_devices[i].kind = kind;
            return &g_devices[i];
        }
    }
    log_line("device table full, not tracking %p", dev);
    return NULL;
}

static int patch_slot(void **vtbl, int slot, void *hook) {
    DWORD old;
    if (!VirtualProtect(&vtbl[slot], sizeof(void *), PAGE_EXECUTE_READWRITE, &old)) {
        log_line("VirtualProtect failed on slot %d (err %lu)", slot, GetLastError());
        return -1;
    }
    vtbl[slot] = hook;
    VirtualProtect(&vtbl[slot], sizeof(void *), old, &old);
    return 0;
}

static const char *dev_name(void *dev) {
    tracked_device *d = find_device(dev);
    return sote_device_name(d ? d->kind : DEV_OTHER);
}

/* True if addr is inside the game exe's .data section, so reading it can't fault. */
static int in_data_section(uint32_t addr) {
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return 0;
    }
    IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return 0;
    }
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        if (memcmp(sec->Name, ".data", 6) == 0) {
            uint32_t start = (uint32_t)(uintptr_t)(base + sec->VirtualAddress);
            return addr >= start && addr + sizeof(LONG) <= start + sec->Misc.VirtualSize;
        }
    }
    return 0;
}

/* On-foot play: the mode value equals gameplay_value and the level kind equals level_value. If the mode
   address is unusable, act as if always in gameplay (Y dropped everywhere rather than reading a bad address);
   if only the level address is, skip that check. */
static int gameplay_active(void) {
    static int checked, valid, level_valid, was = -1;
    if (!checked) {
        checked = 1;
        valid = in_data_section(g_gameplay_flag);
        level_valid = in_data_section(g_level_flag);
        if (!valid) {
            log_line("gameplay flag 0x%08lX not usable; dropping Y everywhere", (unsigned long)g_gameplay_flag);
        }
        if (!level_valid) {
            log_line("level flag 0x%08lX not usable; vehicle levels may get on-foot controls",
                     (unsigned long)g_level_flag);
        }
    }
    if (!valid) {
        return 1;
    }
    LONG value = *(volatile LONG *)(uintptr_t)g_gameplay_flag;
    LONG level = level_valid ? *(volatile LONG *)(uintptr_t)g_level_flag : g_level_value;
    int active = sote_on_foot(value, g_gameplay_value, level, g_level_value);
    if (active != was) {
        log_line("mode %ld level %ld: %s", value, level, active ? "on-foot play" : "menu, vehicle or other");
        was = active;
    }
    return active;
}

/* The game reads keys from window messages, so we ask Windows for the physical key state ourselves. */
static int aim_key_held(void) {
    static int was_held = -1;
    int held = (GetAsyncKeyState(g_swap_enabled ? VK_RBUTTON : g_aim_key) & 0x8000) != 0;
    if (held != was_held) {
        log_line("aim key %s", held ? "down" : "up");
        was_held = held;
    }
    return held;
}

typedef HRESULT(WINAPI *qi_fn)(void *, REFIID, void **);
typedef HRESULT(WINAPI *acquire_fn)(void *);
typedef HRESULT(WINAPI *get_state_fn)(void *, DWORD, void *);
typedef HRESULT(WINAPI *get_data_fn)(void *, DWORD, di_object_data *, DWORD *, DWORD);
typedef HRESULT(WINAPI *set_format_fn)(void *, const di_data_format *);
typedef HRESULT(WINAPI *set_coop_fn)(void *, HWND, DWORD);

static void hook_device(void *dev);

static HRESULT WINAPI hook_dev_qi(void *self, REFIID riid, void **out) {
    HRESULT hr = ((qi_fn)find_vtbl(self)->orig[DEV_QUERY_INTERFACE])(self, riid, out);
    char iid[39];
    sote_format_guid((const sote_guid *)riid, iid, sizeof iid);
    EnterCriticalSection(&g_lock);
    log_line("%s QueryInterface %s -> 0x%08lX", dev_name(self), iid, (unsigned long)hr);
    if (SUCCEEDED(hr) && out && *out && *out != self) {
        tracked_device *src = find_device(self);
        track_device(*out, src ? src->kind : DEV_OTHER);
        hook_device(*out);
    }
    LeaveCriticalSection(&g_lock);
    return hr;
}

static HRESULT WINAPI hook_dev_acquire(void *self) {
    HRESULT hr = ((acquire_fn)find_vtbl(self)->orig[DEV_ACQUIRE])(self);
    log_line("%s Acquire -> 0x%08lX", dev_name(self), (unsigned long)hr);
    return hr;
}

/* True if addr holds committed, writable memory for one float. The heading lives in a DLL the game loads
   itself, so this is asked each time rather than once. */
static int writable_float(uint32_t addr) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!addr || !VirtualQuery((void *)(uintptr_t)addr, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT ||
        (mbi.Protect & PAGE_GUARD)) {
        return 0;
    }
    DWORD p = mbi.Protect & 0xFF;
    if (p != PAGE_READWRITE && p != PAGE_EXECUTE_READWRITE && p != PAGE_WRITECOPY &&
        p != PAGE_EXECUTE_WRITECOPY) {
        return 0;
    }
    return addr + sizeof(float) <= (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
}

/* Moves mouse X into the saved strafe heading and zeroes it, so the game doesn't strafe with it too. */
static void turn_while_strafing(LONG *mouse_x) {
    static int warned;
    if (*mouse_x == 0) {
        return;
    }
    uint32_t player = writable_float(g_player_pointer) ? *(volatile uint32_t *)(uintptr_t)g_player_pointer : 0;
    uint32_t addr = sote_field_address(player, g_heading_offset);
    if (!writable_float(addr)) {
        if (!warned) {
            warned = 1;
            log_line("strafe heading not usable (player 0x%08lX); no turning while strafing", (unsigned long)player);
        }
        return;
    }
    volatile float *heading = (volatile float *)(uintptr_t)addr;
    /* NaN means the value doesn't look like a heading, in case the address means something else here. */
    float next = sote_turn_heading(*heading, *mouse_x, g_strafe_turn_scale);
    if (isnan(next)) {
        return;
    }
    *heading = next;
    *mouse_x = 0;
}

/* The game reads these instead of its stick once the movement patch is in (docs/how-it-works.md#walking-while-aiming). */
static volatile float g_walk[SOTE_WALK_VALUES];
#define STICK_X 0x8A5C60 /* the game's stick X, which mouse X drives when not aiming */
#define N64_BUTTONS 0x8A5C68 /* the game's virtual controller buttons; 0x400 = aim */
/* The game's aim look (yaw, pitch, then copies of both). It only updates them while aiming, so the view would keep
   its last pitch after aim off; the DLL zeroes them then. */
#define AIM_LOOK 0x6F09FC
#define AIM_LOOK_COUNT 4
static float g_aim_turn;

static int apply_move_patch(void) {
    for (size_t i = 0; i < sote_move_patch_count; i++) {
        const sote_code_patch *p = &sote_move_patches[i];
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((LPCVOID)(uintptr_t)p->addr, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT ||
            memcmp((const void *)(uintptr_t)p->addr, p->expect, p->len) != 0) {
            log_line("movement patch skipped: code at 0x%08lX is not what was expected (different game version?)",
                     (unsigned long)p->addr);
            return 0;
        }
    }
    for (size_t i = 0; i < sote_move_patch_count; i++) {
        const sote_code_patch *p = &sote_move_patches[i];
        uint8_t bytes[6];
        int n = sote_patch_bytes(p, (uint32_t)(uintptr_t)&g_walk[p->target], bytes);
        BYTE *at = (BYTE *)(uintptr_t)p->addr;
        DWORD old;
        if (!n || !VirtualProtect(at, (SIZE_T)n, PAGE_EXECUTE_READWRITE, &old)) {
            /* Earlier sites may already be patched; they only read our values, which stay valid. */
            log_line("movement patch failed at 0x%08lX, error %lu", (unsigned long)p->addr,
                     (unsigned long)GetLastError());
            return 0;
        }
        memcpy(at, bytes, (size_t)n);
        VirtualProtect(at, (SIZE_T)n, old, &old);
        FlushInstructionCache(GetCurrentProcess(), at, (SIZE_T)n);
    }
    log_line("movement patch applied (%u sites)", (unsigned)sote_move_patch_count);
    return 1;
}

static int key_down(int vk) {
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

/* Runs on every mouse read: patches once on foot, then keeps the walk values current. While aiming (not
   strafing, which turns by heading), mouse X turns Dash's body and is kept from the game, which would turn his head. */
static void update_free_aim(LONG *mouse, int on_foot) {
    static int tried;
    if (!g_free_aim || !g_wasd_enabled) {
        return;
    }
    if (!tried && on_foot) {
        tried = 1;
        g_key_state.walk_direct = (uint8_t)apply_move_patch();
    }
    if (!g_key_state.walk_direct) {
        return;
    }
    int aiming = on_foot && (g_aim.mode == SOTE_AIM_HOLD ? aim_key_held() : g_aim.visible);
    g_aim_turn = 0.0f;
    if (aiming && !g_key_state.strafe_held) {
        g_aim_turn = sote_aim_turn(mouse[0], g_aim_turn_scale, g_turn_speed);
        mouse[0] = 0;
    }
    g_walk[SOTE_WALK_Y] = sote_walk_y(key_down('W'), key_down('S'));
    float stick_x = *(volatile float *)(uintptr_t)STICK_X;
    g_walk[SOTE_WALK_X] = sote_walk_x(key_down('A'), key_down('D'), g_aim_turn, stick_x);
    g_walk[SOTE_TURN_X] = sote_turn_x(g_aim_turn, stick_x);
}

static void level_look(int aiming, int on_foot) {
    static sote_level level;
    int game_aim = writable_float(N64_BUTTONS) && (*(volatile DWORD *)(uintptr_t)N64_BUTTONS & 0x400);
    if (!sote_level_step(&level, aiming, game_aim) || !on_foot) {
        return;
    }
    if (!writable_float(AIM_LOOK) || !writable_float(AIM_LOOK + (AIM_LOOK_COUNT - 1) * sizeof(float))) {
        return;
    }
    volatile float *look = (volatile float *)(uintptr_t)AIM_LOOK;
    for (int i = 0; i < AIM_LOOK_COUNT; i++) {
        look[i] = 0.0f;
    }
}

/* On-foot play reads mouse movement from the polled state; mouse Y there walks Dash, so it's dropped. */
static HRESULT WINAPI hook_dev_get_state(void *self, DWORD size, void *data) {
    HRESULT hr = ((get_state_fn)find_vtbl(self)->orig[DEV_GET_DEVICE_STATE])(self, size, data);
    EnterCriticalSection(&g_lock);
    tracked_device *d = find_device(self);
    int is_mouse = d && d->kind == DEV_MOUSE && SUCCEEDED(hr) && size >= 8;
    LONG raw_y = is_mouse ? ((const LONG *)data)[1] : 0;
    int on_foot = is_mouse && gameplay_active();
    if (is_mouse) {
        update_free_aim((LONG *)data, on_foot);
    }
    if (is_mouse && g_swap_enabled && size > MOUSE_RIGHT_BUTTON) {
        BYTE *right = (BYTE *)data + MOUSE_RIGHT_BUTTON;
        *right = sote_swap_right_button(&g_swap, *right, on_foot);
    }
    int aiming = on_foot && (g_aim.mode == SOTE_AIM_HOLD ? aim_key_held() : g_aim.visible);
    if (is_mouse) {
        level_look(aiming, on_foot);
    }
    int drop = on_foot && !aiming;
    if (drop) {
        sote_drop_mouse_y_state(data, size);
    } else if (aiming && g_invert_aim && ((LONG *)data)[1] != LONG_MIN) {
        ((LONG *)data)[1] = -((LONG *)data)[1];
    }
    static float turn_remainder;
    if (on_foot) {
        LONG *x = (LONG *)data;
        *x = (LONG)sote_scale_axis(*x, g_turn_speed, &turn_remainder);
    } else {
        turn_remainder = 0.0f;
    }
    if (on_foot && g_key_state.strafe_held) {
        turn_while_strafing((LONG *)data);
    }
    if (on_foot && g_wasd_enabled && size >= 12 && ((const LONG *)data)[2] != 0) {
        sote_wheel_add(&g_wheel, ((const LONG *)data)[2]);
        log_line("wheel %ld: weapon change queued", ((const LONG *)data)[2]);
    }
    if (d && sote_should_log(++d->state_calls)) {
        if (is_mouse) {
            log_line("mouse GetDeviceState #%lu x=%ld y=%ld (%s)", d->state_calls, ((const LONG *)data)[0], raw_y,
                     drop ? "dropped" : "kept");
        } else {
            log_line("%s GetDeviceState #%lu size=%lu -> 0x%08lX", sote_device_name(d->kind), d->state_calls,
                     (unsigned long)size, (unsigned long)hr);
        }
    }
    LeaveCriticalSection(&g_lock);
    return hr;
}

#define KEY_LOG_CAP 300
#define DIK_NUMLOCK 0x45

#define PENDING_MAX 64

/* Rewriting A/D can turn one event into two; extras that don't fit the game's buffer wait here for its next read. */
static di_object_data g_pending[PENDING_MAX];
static DWORD g_pending_count;

static void log_key(DWORD dik, int down, const char *note) {
    static unsigned long lines;
    if (dik != DIK_NUMLOCK && lines < KEY_LOG_CAP) {
        lines++;
        log_line("key 0x%02lX %s%s", (unsigned long)dik, down ? "down" : "up", note);
    }
}

static void push_pending(const di_object_data *src, uint32_t dik, int down) {
    if (g_pending_count >= PENDING_MAX) {
        log_line("key queue full, dropping key 0x%02lX", (unsigned long)dik);
        return;
    }
    di_object_data *ev = &g_pending[g_pending_count++];
    *ev = *src;
    ev->dwOfs = dik;
    ev->dwData = down ? 0x80 : 0;
}

/* The game reads keys as buffered DirectInput events (dwOfs is the DIK scan code).
   New events are rewritten into the queue, then as many queued events as fit go back into the game's buffer. */
static DWORD rewrite_keys(di_object_data *items, DWORD obj_size, DWORD count, DWORD capacity) {
    int playing = gameplay_active();
    int on_foot = g_wasd_enabled && playing;
    for (DWORD i = 0; i < count; i++) {
        const di_object_data *it = (const di_object_data *)((const BYTE *)items + i * obj_size);
        int down = (it->dwData & 0x80) != 0;
        if (g_swap_enabled && (it->dwOfs & 0xFF) == g_aim_dik && !sote_swap_key(&g_swap, down, playing)) {
            log_key(g_aim_dik, down, " -> right click");
            continue;
        }
        if ((it->dwOfs & 0xFF) == g_aim_dik && g_aim.mode != SOTE_AIM_HOLD) {
            int pass = sote_aim_key(&g_aim, down, playing);
            log_key(g_aim_dik, down, pass ? "" : " -> aim mode");
            if (pass) {
                push_pending(it, g_aim_dik, down);
            }
            continue;
        }
        sote_key_event out[3];
        int n = g_wasd_enabled ? sote_translate_key(&g_key_state, it->dwOfs, down, on_foot, out)
                               : sote_translate_key(NULL, it->dwOfs, down, 0, out);
        DWORD dik = it->dwOfs & 0xFF;
        int changed = n != 1 || out[0].dik != dik;
        log_key(dik, down, changed ? " -> rewritten" : "");
        /* Rewritten A/D/E/R only update g_key_state; A and the arrows are sent by the reconcile below, so E and
           strafing share one A without releasing it under each other, and R joins the wheel's W taps. */
        int strafe_input = (dik == 0x1E || dik == 0x20 || dik == 0x12 || dik == 0x13) && changed;
        for (int k = 0; k < n && !strafe_input; k++) {
            push_pending(it, out[k].dik, out[k].down);
        }
    }
    static sote_strafe_keys visible;
    sote_key_event strafe_out[3];
    sote_strafe_keys target = sote_strafe_target(g_key_state.strafe_held, g_key_state.activate_tap);
    if (g_key_state.walk_direct) {
        target.left = target.right = 0;
    }
    int m = sote_strafe_reconcile(&visible, target, strafe_out);
    g_key_state.activate_tap = 0; /* A went down this read (or was already down); next read lets it up */
    di_object_data stamp = {0, 0, GetTickCount(), 0};
    for (int k = 0; k < m; k++) {
        push_pending(&stamp, strafe_out[k].dik, strafe_out[k].down);
    }
    sote_key_event aim_out[1];
    if (g_swap_enabled) {
        int right = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
        if (g_aim.mode == SOTE_AIM_HOLD) {
            if (sote_swap_hold_reconcile(&g_swap, right, playing, g_aim_dik, aim_out)) {
                log_line("right click: aim %s", aim_out[0].down ? "on" : "off");
                push_pending(&stamp, aim_out[0].dik, aim_out[0].down);
            }
        } else {
            int edge = sote_swap_right_edge(&g_swap, right);
            if (edge && playing) {
                sote_aim_key(&g_aim, edge > 0, 1);
            }
        }
    }
    if (sote_aim_reconcile(&g_aim, playing, g_aim_dik, aim_out)) {
        log_line("aim %s (aim_mode %d)", aim_out[0].down ? "on" : "off", g_aim.mode);
        push_pending(&stamp, aim_out[0].dik, aim_out[0].down);
    }
    if (g_key_state.weapon_tap) {
        g_key_state.weapon_tap = 0;
        sote_wheel_add(&g_wheel, 120);
    }
    if (!on_foot) {
        g_wheel.pending = 0; /* a release still due is sent below */
    }
    sote_key_event wheel_ev;
    if (sote_wheel_next(&g_wheel, &wheel_ev)) {
        push_pending(&stamp, wheel_ev.dik, wheel_ev.down);
    }
    DWORD written = g_pending_count < capacity ? g_pending_count : capacity;
    for (DWORD i = 0; i < written; i++) {
        memcpy((BYTE *)items + i * obj_size, &g_pending[i], sizeof(di_object_data));
    }
    g_pending_count -= written;
    memmove(g_pending, g_pending + written, g_pending_count * sizeof(di_object_data));
    return written;
}

/* The game also reads mouse buttons as buffered events. On foot the real right button is kept from it and the
   aim key's state is sent in its place (see sote_swap_right_reconcile). */
static DWORD rewrite_mouse_buttons(di_object_data *items, DWORD obj_size, DWORD count, DWORD capacity) {
    int playing = gameplay_active();
    DWORD kept = 0;
    for (DWORD i = 0; i < count; i++) {
        di_object_data *it = (di_object_data *)((BYTE *)items + i * obj_size);
        if (it->dwOfs == MOUSE_RIGHT_BUTTON) {
            g_swap.right_real = (it->dwData & 0x80) != 0;
            continue;
        }
        if (kept != i) {
            memcpy((BYTE *)items + kept * obj_size, it, sizeof(di_object_data));
        }
        kept++;
    }
    int down;
    if (kept < capacity && sote_swap_right_reconcile(&g_swap, playing, &down)) {
        di_object_data ev = {MOUSE_RIGHT_BUTTON, down ? 0x80 : 0, GetTickCount(), 0};
        memcpy((BYTE *)items + kept * obj_size, &ev, sizeof ev);
        kept++;
    }
    return kept;
}

static HRESULT WINAPI hook_dev_get_data(void *self, DWORD obj_size, di_object_data *items, DWORD *inout,
                                        DWORD flags) {
    DWORD capacity = inout ? *inout : 0;
    HRESULT hr = ((get_data_fn)find_vtbl(self)->orig[DEV_GET_DEVICE_DATA])(self, obj_size, items, inout, flags);
    EnterCriticalSection(&g_lock);
    tracked_device *d = find_device(self);
    if (d && d->kind == DEV_MOUSE && g_swap_enabled && SUCCEEDED(hr) && items && inout && flags == 0 &&
        obj_size >= sizeof(di_object_data)) {
        *inout = rewrite_mouse_buttons(items, obj_size, *inout, capacity);
    }
    /* flags 0 only: a peek (DIGDD_PEEK) must not consume our queue. */
    if (d && d->kind == DEV_KEYBOARD && SUCCEEDED(hr) && items && inout && flags == 0 &&
        obj_size >= sizeof(di_object_data)) {
        *inout = rewrite_keys(items, obj_size, *inout, capacity);
    }
    LeaveCriticalSection(&g_lock);
    return hr;
}

static HRESULT WINAPI hook_dev_set_format(void *self, const di_data_format *fmt) {
    HRESULT hr = ((set_format_fn)find_vtbl(self)->orig[DEV_SET_DATA_FORMAT])(self, fmt);
    if (fmt) {
        log_line("%s SetDataFormat datasize=%lu objs=%lu -> 0x%08lX", dev_name(self), (unsigned long)fmt->dwDataSize,
                 (unsigned long)fmt->dwNumObjs, (unsigned long)hr);
        const DWORD *obj = (const DWORD *)fmt->rgodf; /* DIOBJECTDATAFORMAT: pguid, dwOfs, dwType, dwFlags */
        for (DWORD i = 0; obj && fmt->dwNumObjs <= 8 && i < fmt->dwNumObjs; i++, obj += 4) {
            log_line("  obj %lu ofs=%lu type=0x%08lX", (unsigned long)i, (unsigned long)obj[1], (unsigned long)obj[2]);
        }
    }
    return hr;
}

static HRESULT WINAPI hook_dev_set_coop(void *self, HWND wnd, DWORD flags) {
    HRESULT hr = ((set_coop_fn)find_vtbl(self)->orig[DEV_SET_COOPERATIVE_LEVEL])(self, wnd, flags);
    log_line("%s SetCooperativeLevel flags=0x%lX -> 0x%08lX", dev_name(self), (unsigned long)flags,
             (unsigned long)hr);
    return hr;
}

/* Patches the vtable in place, so every device sharing it is hooked; originals are kept per vtable. */
static void hook_device(void *dev) {
    void **vtbl = *(void ***)dev;
    if (find_vtbl(dev)) {
        return;
    }
    hooked_vtbl *slot = NULL;
    for (int i = 0; i < MAX_VTBLS; i++) {
        if (!g_vtbls[i].vtbl) {
            slot = &g_vtbls[i];
            break;
        }
    }
    if (!slot) {
        log_line("vtable table full, device %p not hooked", dev);
        return;
    }
    slot->vtbl = vtbl;
    for (int i = 0; i < DEV_VTBL_SLOTS; i++) {
        slot->orig[i] = vtbl[i];
    }
    patch_slot(vtbl, DEV_QUERY_INTERFACE, (void *)hook_dev_qi);
    patch_slot(vtbl, DEV_ACQUIRE, (void *)hook_dev_acquire);
    patch_slot(vtbl, DEV_GET_DEVICE_STATE, (void *)hook_dev_get_state);
    patch_slot(vtbl, DEV_GET_DEVICE_DATA, (void *)hook_dev_get_data);
    patch_slot(vtbl, DEV_SET_DATA_FORMAT, (void *)hook_dev_set_format);
    patch_slot(vtbl, DEV_SET_COOPERATIVE_LEVEL, (void *)hook_dev_set_coop);
    log_line("hooked device vtable %p", (void *)vtbl);
}

typedef HRESULT(WINAPI *create_device_fn)(void *, REFGUID, void **, void *);

static HRESULT WINAPI hook_create_device(void *self, REFGUID guid, void **out, void *outer) {
    HRESULT hr = ((create_device_fn)g_orig_create_device)(self, guid, out, outer);
    char text[39];
    sote_format_guid((const sote_guid *)guid, text, sizeof text);
    sote_device_kind kind = sote_classify_device((const sote_guid *)guid);
    EnterCriticalSection(&g_lock);
    log_line("CreateDevice %s (%s) -> 0x%08lX", text, sote_device_name(kind), (unsigned long)hr);
    if (SUCCEEDED(hr) && out && *out) {
        track_device(*out, kind);
        hook_device(*out);
    }
    LeaveCriticalSection(&g_lock);
    return hr;
}

static int load_real(void) {
    if (g_real_create_a) {
        return 0;
    }
    char path[MAX_PATH];
    UINT n = GetSystemDirectoryA(path, MAX_PATH);
    if (n == 0 || n + 12 >= MAX_PATH) {
        log_line("GetSystemDirectory failed");
        return -1;
    }
    strcat(path, "\\dinput.dll");
    g_real = LoadLibraryA(path);
    if (!g_real) {
        log_line("could not load real %s (err %lu)", path, GetLastError());
        return -1;
    }
    g_real_create_a = (create_a_fn)GetProcAddress(g_real, "DirectInputCreateA");
    if (!g_real_create_a) {
        log_line("real dinput.dll has no DirectInputCreateA");
        return -1;
    }
    log_line("loaded real %s", path);
    return 0;
}

__declspec(dllexport) HRESULT WINAPI DirectInputCreateA(HINSTANCE inst, DWORD version, void **out, void *outer) {
    if (load_real() != 0) {
        return E_FAIL;
    }
    load_config();
    HRESULT hr = g_real_create_a(inst, version, out, outer);
    log_line("DirectInputCreateA version=0x%04lX -> 0x%08lX", (unsigned long)version, (unsigned long)hr);
    if (SUCCEEDED(hr) && out && *out) {
        void **vtbl = *(void ***)*out;
        EnterCriticalSection(&g_lock);
        if (vtbl[DI_CREATE_DEVICE] != (void *)hook_create_device) {
            g_orig_create_device = vtbl[DI_CREATE_DEVICE];
            patch_slot(vtbl, DI_CREATE_DEVICE, (void *)hook_create_device);
        }
        LeaveCriticalSection(&g_lock);
    }
    return hr;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        InitializeCriticalSection(&g_lock);
        open_log();
        log_line("sote-modern-controls loaded");
    } else if (reason == DLL_PROCESS_DETACH) {
        log_line("unloading");
        if (g_log) {
            fclose(g_log);
        }
    }
    return TRUE;
}
