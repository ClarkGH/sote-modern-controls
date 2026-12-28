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

static void test_parse_key(void) {
    CHECK(sote_parse_key("V", 0) == 'V');
    CHECK(sote_parse_key("v", 0) == 'V');
    CHECK(sote_parse_key("7", 0) == '7');
    CHECK(sote_parse_key("", 'V') == 'V');
    CHECK(sote_parse_key("VV", 'V') == 'V');
    CHECK(sote_parse_key("-", 'V') == 'V');
    CHECK(sote_parse_key(NULL, 'V') == 'V');
}

static void test_parse_address(void) {
    CHECK(sote_parse_address("0x766D4C", 1) == 0x766D4C);
    CHECK(sote_parse_address("0X766d4c", 1) == 0x766D4C);
    CHECK(sote_parse_address("0xFFFFFFFF", 1) == 0xFFFFFFFFu);
    CHECK(sote_parse_address("0x100000000", 1) == 1);
    CHECK(sote_parse_address("80EF98", 1) == 1);
    CHECK(sote_parse_address("0x", 1) == 1);
    CHECK(sote_parse_address("0x80EG98", 1) == 1);
    CHECK(sote_parse_address("", 1) == 1);
    CHECK(sote_parse_address(NULL, 1) == 1);
}

static void test_wasd_to_dik_arrow(void) {
    CHECK(sote_wasd_to_dik_arrow(0x11) == 0xC8);
    CHECK(sote_wasd_to_dik_arrow(0x1E) == 0xCB);
    CHECK(sote_wasd_to_dik_arrow(0x1F) == 0xD0);
    CHECK(sote_wasd_to_dik_arrow(0x20) == 0xCD);
    CHECK(sote_wasd_to_dik_arrow(0xC8) == 0);
    CHECK(sote_wasd_to_dik_arrow(0x2F) == 0);
    CHECK(sote_wasd_to_dik_arrow(0) == 0);
}

int main(void) {
    test_wasd_to_dik_arrow();
    test_parse_address();
    test_parse_key();
    test_format_guid();
    test_classify();
    test_should_log();
    test_drop_mouse_y_state();
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
