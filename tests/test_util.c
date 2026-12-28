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

static int run(sote_key_state *st, uint32_t dik, int down, int on_foot, sote_key_event out[3]) {
    return sote_translate_key(st, dik, down, on_foot, out);
}

static void test_translate_w_s(void) {
    sote_key_state st = {0};
    sote_key_event out[3];
    CHECK(run(&st, 0x11, 1, 1, out) == 1 && out[0].dik == 0xC8 && out[0].down == 1);
    CHECK(run(&st, 0x11, 0, 1, out) == 1 && out[0].dik == 0xC8 && out[0].down == 0);
    CHECK(run(&st, 0x1F, 1, 1, out) == 1 && out[0].dik == 0xD0 && out[0].down == 1);
}

static void test_translate_strafe(void) {
    sote_key_state st = {0};
    sote_key_event out[3];
    /* A down: strafe key A held, then left arrow. */
    CHECK(run(&st, 0x1E, 1, 1, out) == 2);
    CHECK(out[0].dik == 0x1E && out[0].down == 1 && out[1].dik == 0xCB && out[1].down == 1);
    /* D down while A held: only the right arrow, A is already down. */
    CHECK(run(&st, 0x20, 1, 1, out) == 1 && out[0].dik == 0xCD && out[0].down == 1);
    /* A up while D held: left arrow up, strafe key stays down. */
    CHECK(run(&st, 0x1E, 0, 1, out) == 1 && out[0].dik == 0xCB && out[0].down == 0);
    /* D up: right arrow up, then strafe key released. */
    CHECK(run(&st, 0x20, 0, 1, out) == 2);
    CHECK(out[0].dik == 0xCD && out[0].down == 0 && out[1].dik == 0x1E && out[1].down == 0);
    CHECK(st.strafe_held == 0);
}

static void test_translate_repeat_down_ignored(void) {
    sote_key_state st = {0};
    sote_key_event out[3];
    CHECK(run(&st, 0x20, 1, 1, out) == 2);
    CHECK(run(&st, 0x20, 1, 1, out) == 0);
}

static void test_translate_menu_and_stuck_keys(void) {
    sote_key_state st = {0};
    sote_key_event out[3];
    /* In a menu, W passes through. */
    CHECK(run(&st, 0x11, 1, 0, out) == 1 && out[0].dik == 0x11 && out[0].down == 1);
    CHECK(run(&st, 0x11, 0, 0, out) == 1 && out[0].dik == 0x11);
    /* Pressed in play, released in a menu: the release still matches the press. */
    CHECK(run(&st, 0x11, 1, 1, out) == 1 && out[0].dik == 0xC8);
    CHECK(run(&st, 0x11, 0, 0, out) == 1 && out[0].dik == 0xC8 && out[0].down == 0);
    /* Pressed in a menu, released in play: passes through untranslated. */
    CHECK(run(&st, 0x1E, 1, 0, out) == 1 && out[0].dik == 0x1E);
    CHECK(run(&st, 0x1E, 0, 1, out) == 1 && out[0].dik == 0x1E && out[0].down == 0);
    CHECK(st.strafe_held == 0);
}

static void test_translate_other_keys(void) {
    sote_key_state st = {0};
    sote_key_event out[3];
    CHECK(run(&st, 0x01, 1, 1, out) == 1 && out[0].dik == 0x01 && out[0].down == 1);
    CHECK(run(&st, 0xCB, 1, 1, out) == 1 && out[0].dik == 0xCB);
    CHECK(sote_translate_key(NULL, 0x11, 1, 1, out) == 1 && out[0].dik == 0x11);
}

static void test_strafe_target(void) {
    sote_strafe_keys t = sote_strafe_target(1, 0);
    CHECK(t.a == 1 && t.left == 1 && t.right == 0);
    t = sote_strafe_target(3, 0);
    CHECK(t.a == 1 && t.left == 1 && t.right == 1);
    t = sote_strafe_target(2, 1);
    CHECK(t.a == 0 && t.left == 0 && t.right == 0);
    t = sote_strafe_target(0, 0);
    CHECK(t.a == 0 && t.left == 0 && t.right == 0);
}

static void test_strafe_reconcile(void) {
    sote_strafe_keys visible = {0, 0, 0};
    sote_key_event out[3];
    /* Start strafing left: A down, then left arrow down. */
    CHECK(sote_strafe_reconcile(&visible, sote_strafe_target(1, 0), out) == 2);
    CHECK(out[0].dik == 0x1E && out[0].down == 1 && out[1].dik == 0xCB && out[1].down == 1);
    /* Same target again: nothing to send. */
    CHECK(sote_strafe_reconcile(&visible, sote_strafe_target(1, 0), out) == 0);
    /* Turn frame: left arrow up first, then A up. */
    CHECK(sote_strafe_reconcile(&visible, sote_strafe_target(1, 1), out) == 2);
    CHECK(out[0].dik == 0xCB && out[0].down == 0 && out[1].dik == 0x1E && out[1].down == 0);
    /* Switch from left to right while A stays down. */
    sote_strafe_reconcile(&visible, sote_strafe_target(1, 0), out);
    CHECK(sote_strafe_reconcile(&visible, sote_strafe_target(2, 0), out) == 2);
    CHECK(out[0].dik == 0xCB && out[0].down == 0 && out[1].dik == 0xCD && out[1].down == 1);
    CHECK(visible.a == 1 && visible.left == 0 && visible.right == 1);
    CHECK(sote_strafe_reconcile(NULL, sote_strafe_target(1, 0), out) == 0);
}

int main(void) {
    test_strafe_target();
    test_strafe_reconcile();
    test_translate_w_s();
    test_translate_strafe();
    test_translate_repeat_down_ignored();
    test_translate_menu_and_stuck_keys();
    test_translate_other_keys();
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
