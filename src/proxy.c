/* dinput.dll proxy for Shadows.exe: logs DirectInput use and drops mouse Y (slice 2). See docs/how-it-works.md. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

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
    unsigned long state_calls, data_calls;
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

static void open_log(void) {
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(g_self, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        return;
    }
    static const char name[] = "sote-modern-controls.log";
    char *slash = strrchr(path, '\\');
    if (!slash || (size_t)(slash - path) + sizeof name >= MAX_PATH) {
        return;
    }
    strcpy(slash + 1, name);
    g_log = fopen(path, "w");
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

typedef HRESULT(WINAPI *qi_fn)(void *, REFIID, void **);
typedef HRESULT(WINAPI *acquire_fn)(void *);
typedef HRESULT(WINAPI *get_state_fn)(void *, DWORD, void *);
typedef HRESULT(WINAPI *get_data_fn)(void *, DWORD, di_object_data *, DWORD *, DWORD);
typedef HRESULT(WINAPI *set_format_fn)(void *, const di_data_format *);
typedef HRESULT(WINAPI *set_coop_fn)(void *, HWND, DWORD);

static void hook_device(void *dev);

static HRESULT WINAPI hook_dev_qi(void *self, REFIID riid, void **out) {
    hooked_vtbl *v = find_vtbl(self);
    HRESULT hr = ((qi_fn)v->orig[DEV_QUERY_INTERFACE])(self, riid, out);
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

static HRESULT WINAPI hook_dev_get_state(void *self, DWORD size, void *data) {
    HRESULT hr = ((get_state_fn)find_vtbl(self)->orig[DEV_GET_DEVICE_STATE])(self, size, data);
    EnterCriticalSection(&g_lock);
    tracked_device *d = find_device(self);
    int32_t raw_y = 0;
    if (d && d->kind == DEV_MOUSE && SUCCEEDED(hr)) {
        raw_y = sote_drop_mouse_y_state(data, size);
    }
    if (d && sote_should_log(++d->state_calls)) {
        if (d->kind == DEV_MOUSE && SUCCEEDED(hr) && size >= 12) {
            const LONG *axes = (const LONG *)data;
            log_line("mouse GetDeviceState #%lu size=%lu x=%ld y=%ld (dropped) z=%ld", d->state_calls,
                     (unsigned long)size, axes[0], (long)raw_y, axes[2]);
        } else {
            log_line("%s GetDeviceState #%lu size=%lu -> 0x%08lX", sote_device_name(d->kind),
                     d->state_calls, (unsigned long)size, (unsigned long)hr);
        }
    }
    LeaveCriticalSection(&g_lock);
    return hr;
}

static HRESULT WINAPI hook_dev_get_data(void *self, DWORD obj_size, di_object_data *items, DWORD *inout,
                                        DWORD flags) {
    HRESULT hr = ((get_data_fn)find_vtbl(self)->orig[DEV_GET_DEVICE_DATA])(self, obj_size, items, inout, flags);
    EnterCriticalSection(&g_lock);
    tracked_device *d = find_device(self);
    DWORD count = (SUCCEEDED(hr) && inout) ? *inout : 0;
    uint32_t dropped = 0;
    if (d && d->kind == DEV_MOUSE && items) {
        dropped = sote_drop_mouse_y_events(items, obj_size, count);
    }
    if (d && sote_should_log(++d->data_calls)) {
        log_line("%s GetDeviceData #%lu objsize=%lu count=%lu dropped_y=%lu flags=0x%lX -> 0x%08lX",
                 sote_device_name(d->kind), d->data_calls, (unsigned long)obj_size, (unsigned long)count,
                 (unsigned long)dropped, (unsigned long)flags, (unsigned long)hr);
        if (SUCCEEDED(hr) && items && obj_size >= sizeof(di_object_data)) {
            for (DWORD i = 0; i < count && i < 4; i++) {
                const di_object_data *it = (const di_object_data *)((const BYTE *)items + i * obj_size);
                log_line("  ofs=%lu data=%ld", (unsigned long)it->dwOfs, (long)it->dwData);
            }
        }
    }
    LeaveCriticalSection(&g_lock);
    return hr;
}

static HRESULT WINAPI hook_dev_set_format(void *self, const di_data_format *fmt) {
    HRESULT hr = ((set_format_fn)find_vtbl(self)->orig[DEV_SET_DATA_FORMAT])(self, fmt);
    if (fmt) {
        log_line("%s SetDataFormat datasize=%lu objs=%lu flags=0x%lX -> 0x%08lX", dev_name(self),
                 (unsigned long)fmt->dwDataSize, (unsigned long)fmt->dwNumObjs, (unsigned long)fmt->dwFlags,
                 (unsigned long)hr);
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
        log_line("sote-modern-controls slice 2 loaded");
    } else if (reason == DLL_PROCESS_DETACH) {
        log_line("unloading");
        if (g_log) {
            fclose(g_log);
        }
    }
    return TRUE;
}
