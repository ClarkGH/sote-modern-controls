#include "../src/util.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                \
        }                                                              \
    } while (0)

static void test_format_guid(void) {
    sote_guid g = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
    char buf[39];
    CHECK(sote_format_guid(&g, buf, sizeof buf) == 0);
    CHECK(strcmp(buf, "{6F1D2B60-D5A0-11CF-BFC7-444553540000}") == 0);

    char small[38];
    CHECK(sote_format_guid(&g, small, sizeof small) == -1);
    CHECK(sote_format_guid(NULL, buf, sizeof buf) == -1);
    CHECK(sote_format_guid(&g, NULL, 39) == -1);
}

static void test_classify(void) {
    sote_guid mouse = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
    sote_guid keyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
    sote_guid joystick = {0x12345678, 0, 0, {0}};
    CHECK(sote_classify_device(&mouse) == DEV_MOUSE);
    CHECK(sote_classify_device(&keyboard) == DEV_KEYBOARD);
    CHECK(sote_classify_device(&joystick) == DEV_OTHER);
    CHECK(sote_classify_device(NULL) == DEV_OTHER);
    CHECK(strcmp(sote_device_name(DEV_MOUSE), "mouse") == 0);
    CHECK(strcmp(sote_device_name((sote_device_kind)99), "other") == 0);
}

static void test_should_log(void) {
    CHECK(!sote_should_log(0));
    CHECK(sote_should_log(1));
    CHECK(sote_should_log(20));
    CHECK(!sote_should_log(21));
    CHECK(!sote_should_log(499));
    CHECK(sote_should_log(500));
    CHECK(sote_should_log(1000));
}

static void test_drop_mouse_y_state(void) {
    int32_t state[4] = {5, -42, 0, 0};
    CHECK(sote_drop_mouse_y_state(state, sizeof state) == -42);
    CHECK(state[0] == 5 && state[1] == 0);

    int32_t tiny[1] = {7};
    CHECK(sote_drop_mouse_y_state(tiny, sizeof tiny) == 0);
    CHECK(tiny[0] == 7);
    CHECK(sote_drop_mouse_y_state(NULL, 16) == 0);
}

static void test_drop_mouse_y_events(void) {
    /* dwOfs, dwData, dwTimeStamp, dwSequence */
    uint32_t events[4][4] = {
        {0, 3, 100, 1},
        {4, (uint32_t)-9, 100, 2},
        {12, 128, 101, 3},
        {4, 2, 102, 4},
    };
    CHECK(sote_drop_mouse_y_events(events, 16, 4) == 2);
    CHECK(events[0][1] == 3);
    CHECK(events[1][1] == 0 && events[1][2] == 100);
    CHECK(events[2][1] == 128);
    CHECK(events[3][1] == 0);

    uint32_t untouched[1][4] = {{4, 5, 0, 0}};
    CHECK(sote_drop_mouse_y_events(untouched, 16, 0) == 0);
    CHECK(untouched[0][1] == 5);
    CHECK(sote_drop_mouse_y_events(untouched, 8, 1) == 0);
    CHECK(sote_drop_mouse_y_events(NULL, 16, 1) == 0);

    /* Larger item sizes must stride correctly. */
    uint32_t wide[2][6] = {{4, 7, 0, 0, 0, 0}, {4, 8, 0, 0, 0, 0}};
    CHECK(sote_drop_mouse_y_events(wide, 24, 2) == 2);
    CHECK(wide[0][1] == 0 && wide[1][1] == 0);
}

int main(void) {
    test_format_guid();
    test_classify();
    test_should_log();
    test_drop_mouse_y_state();
    test_drop_mouse_y_events();
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
