#include "../src/util.h"

#include <math.h>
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
    CHECK(sote_parse_key("SPACE", 'V') == 0x20);
    CHECK(sote_parse_key("space", 'V') == 0x20);
    CHECK(sote_parse_key("SPAC", 'V') == 'V');
    CHECK(sote_parse_key("SPACEBAR", 'V') == 'V');
    CHECK(sote_parse_key(" ", 'V') == 'V');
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

static void test_translate_walk_direct(void) {
    sote_key_state st = {0};
    sote_key_event out[3];
    CHECK(run(&st, 0x11, 1, 1, out) == 1 && out[0].dik == 0xC8 && out[0].down == 1);
    st.walk_direct = 1;
    CHECK(run(&st, 0x11, 0, 1, out) == 1 && out[0].dik == 0xC8 && out[0].down == 0);
    CHECK(run(&st, 0x1F, 1, 1, out) == 0);
    CHECK(run(&st, 0x1F, 0, 1, out) == 1 && out[0].dik == 0xD0 && out[0].down == 0);
    CHECK(run(&st, 0x11, 1, 0, out) == 1 && out[0].dik == 0x11 && out[0].down == 1);
    CHECK(run(&st, 0x1E, 1, 1, out) == 1 && out[0].dik == 0x1E && out[0].down == 1);
    CHECK(run(&st, 0x20, 1, 1, out) == 0 && st.strafe_held == 3);
    CHECK(run(&st, 0x1E, 0, 1, out) == 1 && out[0].dik == 0xCB && out[0].down == 0);
    CHECK(run(&st, 0x20, 0, 1, out) == 2 && out[0].dik == 0xCD && out[1].dik == 0x1E && out[1].down == 0);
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

static void test_translate_activate(void) {
    sote_key_state st = {0};
    sote_key_event out[3];
    /* On foot, pressing E taps the game's activate key A; releasing E sends nothing. */
    CHECK(run(&st, 0x12, 1, 1, out) == 1 && out[0].dik == 0x1E && out[0].down == 1);
    CHECK(st.activate_tap == 1);
    CHECK(run(&st, 0x12, 0, 1, out) == 0);
    /* The tap holds A for one read, then lets it up. */
    sote_strafe_keys visible = {0, 0, 0};
    CHECK(sote_strafe_reconcile(&visible, sote_strafe_target(0, st.activate_tap), out) == 1 && out[0].dik == 0x1E &&
          out[0].down == 1);
    st.activate_tap = 0;
    CHECK(sote_strafe_reconcile(&visible, sote_strafe_target(0, st.activate_tap), out) == 1 && out[0].dik == 0x1E &&
          out[0].down == 0);
    /* In a menu, E passes through. */
    CHECK(run(&st, 0x12, 1, 0, out) == 1 && out[0].dik == 0x12);
    CHECK(run(&st, 0x12, 0, 0, out) == 1 && out[0].dik == 0x12);
    CHECK(st.activate_tap == 0);
}

static void test_translate_weapon_key(void) {
    sote_key_state st = {0};
    sote_key_event out[3];
    /* On foot, pressing R asks for one W tap; releasing R sends nothing. */
    CHECK(run(&st, 0x13, 1, 1, out) == 1 && out[0].dik == 0x11 && out[0].down == 1);
    CHECK(st.weapon_tap == 1);
    st.weapon_tap = 0;
    CHECK(run(&st, 0x13, 0, 1, out) == 0);
    CHECK(st.weapon_tap == 0);
    /* In a menu, R passes through. */
    CHECK(run(&st, 0x13, 1, 0, out) == 1 && out[0].dik == 0x13);
    CHECK(run(&st, 0x13, 0, 0, out) == 1 && out[0].dik == 0x13);
}

static void test_strafe_target_activate(void) {
    sote_strafe_keys t = sote_strafe_target(0, 1);
    CHECK(t.a == 1 && t.left == 0 && t.right == 0);
    t = sote_strafe_target(2, 1);
    CHECK(t.a == 1 && t.left == 0 && t.right == 1);
    /* The tap ending while strafing keeps A down. */
    sote_strafe_keys visible = sote_strafe_target(1, 1);
    sote_key_event out[3];
    CHECK(sote_strafe_reconcile(&visible, sote_strafe_target(1, 0), out) == 0);
}

static void test_strafe_target(void) {
    sote_strafe_keys t = sote_strafe_target(1, 0);
    CHECK(t.a == 1 && t.left == 1 && t.right == 0);
    t = sote_strafe_target(3, 0);
    CHECK(t.a == 1 && t.left == 1 && t.right == 1);
    t = sote_strafe_target(0, 0);
    CHECK(t.a == 0 && t.left == 0 && t.right == 0);
}

static int near(float a, float b) {
    return fabsf(a - b) < 1e-3f;
}

static void test_wrap_degrees(void) {
    CHECK(near(sote_wrap_degrees(0.0f), 0.0f));
    CHECK(near(sote_wrap_degrees(179.0f), 179.0f));
    CHECK(near(sote_wrap_degrees(181.0f), -179.0f));
    CHECK(near(sote_wrap_degrees(-181.0f), 179.0f));
    CHECK(near(sote_wrap_degrees(540.0f), -180.0f));
    CHECK(near(sote_wrap_degrees(-720.5f), -0.5f));
    CHECK(isnan(sote_wrap_degrees(NAN)));
}

static void test_swap(void) {
    sote_swap s = {0};
    CHECK(sote_swap_key(&s, 1, 0) == 1 && !s.key_held);
    CHECK(sote_swap_right_button(&s, 0x80, 0) == 0x80);
    CHECK(sote_swap_key(&s, 1, 1) == 0 && s.key_held);
    CHECK(sote_swap_right_button(&s, 0, 1) == 0x80);
    CHECK(sote_swap_right_button(&s, 0x80, 1) == 0x80);
    CHECK(sote_swap_key(&s, 0, 1) == 0 && !s.key_held);
    CHECK(sote_swap_right_button(&s, 0x80, 1) == 0); /* real right click hidden on foot */
    CHECK(sote_swap_key(&s, 1, 1) == 0);
    CHECK(sote_swap_key(&s, 0, 0) == 1 && !s.key_held); /* leaving foot drops the held state */
    CHECK(sote_swap_key(NULL, 1, 1) == 1);
    CHECK(sote_swap_right_button(NULL, 0x80, 1) == 0x80);
}

static void test_swap_right_reconcile(void) {
    sote_swap s = {0};
    int down = -1;
    CHECK(sote_swap_right_reconcile(&s, 1, &down) == 0);
    s.right_real = 1; /* real right click on foot: hidden */
    CHECK(sote_swap_right_reconcile(&s, 1, &down) == 0);
    s.key_held = 1; /* aim key on foot: game gets right click */
    CHECK(sote_swap_right_reconcile(&s, 1, &down) == 1 && down == 1);
    CHECK(sote_swap_right_reconcile(&s, 1, &down) == 0);
    s.key_held = 0;
    s.right_real = 0;
    CHECK(sote_swap_right_reconcile(&s, 1, &down) == 1 && down == 0);
    s.key_held = 1;
    CHECK(sote_swap_right_reconcile(&s, 1, &down) == 1 && down == 1);
    CHECK(sote_swap_right_reconcile(&s, 0, &down) == 1 && down == 0); /* leaving foot releases it */
    s.right_real = 1;
    CHECK(sote_swap_right_reconcile(&s, 0, &down) == 1 && down == 1); /* off foot: real button */
    CHECK(sote_swap_right_reconcile(NULL, 0, &down) == 0);
    CHECK(sote_swap_right_reconcile(&s, 0, NULL) == 0);
}

static void test_swap_right_edge(void) {
    sote_swap s = {0};
    CHECK(sote_swap_right_edge(&s, 0) == 0);
    CHECK(sote_swap_right_edge(&s, 1) == 1);
    CHECK(sote_swap_right_edge(&s, 1) == 0);
    CHECK(sote_swap_right_edge(&s, 0) == -1);
    CHECK(sote_swap_right_edge(NULL, 1) == 0);
}

static void test_swap_hold_reconcile(void) {
    sote_swap s = {0};
    sote_key_event out[1];
    CHECK(sote_swap_hold_reconcile(&s, 0, 1, 0x39, out) == 0);
    CHECK(sote_swap_hold_reconcile(&s, 1, 0, 0x39, out) == 0); /* off foot: right click is the game's own */
    CHECK(sote_swap_hold_reconcile(&s, 1, 1, 0x39, out) == 1 && out[0].dik == 0x39 && out[0].down == 1);
    CHECK(sote_swap_hold_reconcile(&s, 1, 1, 0x39, out) == 0);
    CHECK(sote_swap_hold_reconcile(&s, 1, 0, 0x39, out) == 1 && out[0].down == 0); /* released on leaving foot */
    CHECK(sote_swap_hold_reconcile(&s, 0, 1, 0x39, out) == 0);
    CHECK(sote_swap_hold_reconcile(NULL, 1, 1, 0x39, out) == 0);
}

static void test_level_step(void) {
    sote_level l = {0};
    CHECK(sote_level_step(&l, 0, 0) == 0); /* never aimed */
    CHECK(sote_level_step(&l, 1, 1) == 0);
    CHECK(sote_level_step(&l, 0, 0) == 1); /* aim off, game already off: one zeroing */
    CHECK(sote_level_step(&l, 0, 0) == 0);
    CHECK(sote_level_step(&l, 1, 1) == 0);
    CHECK(sote_level_step(&l, 0, 1) == 1); /* game still aiming: keep going */
    CHECK(sote_level_step(&l, 0, 1) == 1);
    CHECK(sote_level_step(&l, 0, 0) == 1);
    CHECK(sote_level_step(&l, 0, 0) == 0);
    CHECK(sote_level_step(&l, 1, 1) == 0);
    int n = 0;
    for (int i = 0; i < 100; i++) {
        n += sote_level_step(&l, 0, 1); /* game never lets go: capped */
    }
    CHECK(n == SOTE_LEVEL_FRAMES);
    CHECK(sote_level_step(&l, 1, 1) == 0);
    CHECK(sote_level_step(&l, 0, 1) == 1);
    CHECK(sote_level_step(&l, 1, 1) == 0); /* aim back on stops leveling */
    CHECK(sote_level_step(NULL, 0, 0) == 0);
}

static void test_field_address(void) {
    CHECK(sote_field_address(0x100177B8, 0x14) == 0x100177CC);
    CHECK(sote_field_address(0, 0x14) == 0);
    CHECK(sote_field_address(0xFFFFFFF0, 0x10) == 0);
    CHECK(sote_field_address(0xFFFFFFF0, 0x0F) == 0xFFFFFFFF);
    CHECK(sote_field_address(0x10000000, 0) == 0x10000000);
}

static void test_turn_heading(void) {
    CHECK(near(sote_turn_heading(100.0f, 0, 0.06f), 100.0f));
    CHECK(near(sote_turn_heading(100.0f, 100, 0.06f), 94.0f));
    CHECK(near(sote_turn_heading(100.0f, -100, 0.06f), 106.0f));
    CHECK(near(sote_turn_heading(2.0f, 100, 0.06f), 356.0f));
    CHECK(near(sote_turn_heading(358.0f, -100, 0.06f), 4.0f));
    CHECK(near(sote_turn_heading(360.0f, 0, 0.06f), 0.0f));
    CHECK(isnan(sote_turn_heading(-1.0f, 10, 0.06f)));
    CHECK(isnan(sote_turn_heading(361.0f, 10, 0.06f)));
    CHECK(isnan(sote_turn_heading(NAN, 10, 0.06f)));
    CHECK(isnan(sote_turn_heading(INFINITY, 10, 0.06f)));
}

static void test_wheel(void) {
    sote_wheel w = {0, 0};
    sote_key_event ev;
    CHECK(sote_wheel_next(&w, &ev) == 0);
    sote_wheel_add(&w, 0);
    CHECK(w.pending == 0);
    /* One notch: W down on one read, W up on the next, then nothing. */
    sote_wheel_add(&w, -120);
    CHECK(sote_wheel_next(&w, &ev) == 1 && ev.dik == 0x11 && ev.down == 1);
    CHECK(sote_wheel_next(&w, &ev) == 1 && ev.dik == 0x11 && ev.down == 0);
    CHECK(sote_wheel_next(&w, &ev) == 0);
    /* Small movement counts as one notch; big spins are capped. */
    sote_wheel_add(&w, 30);
    CHECK(w.pending == 1);
    sote_wheel_add(&w, 120 * 10);
    CHECK(w.pending == SOTE_WHEEL_MAX_TAPS);
    /* A tap added while W is down waits for the release first. */
    sote_wheel w2 = {0, 0};
    sote_wheel_add(&w2, 120);
    CHECK(sote_wheel_next(&w2, &ev) == 1 && ev.down == 1);
    sote_wheel_add(&w2, 120);
    CHECK(sote_wheel_next(&w2, &ev) == 1 && ev.down == 0);
    CHECK(sote_wheel_next(&w2, &ev) == 1 && ev.down == 1);
    CHECK(sote_wheel_next(&w2, &ev) == 1 && ev.down == 0);
    CHECK(sote_wheel_next(&w2, &ev) == 0);
    /* Extremes and NULLs don't crash. */
    sote_wheel_add(&w2, INT32_MIN);
    CHECK(w2.pending == SOTE_WHEEL_MAX_TAPS);
    sote_wheel_add(NULL, 120);
    CHECK(sote_wheel_next(NULL, &ev) == 0 && sote_wheel_next(&w2, NULL) == 0);
}

static void test_scale_axis(void) {
    float rem = 0.0f;
    CHECK(sote_scale_axis(10, 1.0f, &rem) == 10 && near(rem, 0.0f));
    CHECK(sote_scale_axis(10, 2.0f, &rem) == 20);
    CHECK(sote_scale_axis(-10, 0.5f, &rem) == -5);
    /* Slow movement at half speed: 1 count per read gives a count every other read. */
    rem = 0.0f;
    long sum = 0;
    for (int i = 0; i < 10; i++) {
        sum += sote_scale_axis(1, 0.5f, &rem);
    }
    CHECK(sum == 5);
    rem = 0.0f;
    sum = 0;
    for (int i = 0; i < 10; i++) {
        sum += sote_scale_axis(-1, 0.5f, &rem);
    }
    CHECK(sum == -5);
    /* Changing direction doesn't leave a big jump behind. */
    rem = 0.0f;
    CHECK(sote_scale_axis(3, 0.5f, &rem) == 1);
    CHECK(sote_scale_axis(-3, 0.5f, &rem) == -1);
    CHECK(fabsf(rem) < 1.0f);
    /* Bad scale or remainder leaves raw alone. */
    rem = 0.0f;
    CHECK(sote_scale_axis(7, 0.0f, &rem) == 7);
    CHECK(sote_scale_axis(7, -1.0f, &rem) == 7);
    CHECK(sote_scale_axis(7, NAN, &rem) == 7);
    CHECK(sote_scale_axis(7, 2.0f, NULL) == 7);
    rem = NAN;
    CHECK(sote_scale_axis(4, 1.0f, &rem) == 4 && near(rem, 0.0f));
}

static void test_parse_turn_speed(void) {
    CHECK(near(sote_parse_turn_speed("1.5", 1.0f), 1.5f));
    CHECK(near(sote_parse_turn_speed("10", 1.0f), 10.0f));
    CHECK(near(sote_parse_turn_speed("0", 1.0f), 1.0f));
    CHECK(near(sote_parse_turn_speed("-2", 1.0f), 1.0f));
    CHECK(near(sote_parse_turn_speed("11", 1.0f), 1.0f));
    CHECK(near(sote_parse_turn_speed("fast", 1.0f), 1.0f));
    CHECK(near(sote_parse_turn_speed("", 1.0f), 1.0f));
}

static void test_on_foot(void) {
    /* Values seen in snapshots: on-foot play 8/12, on-foot menu 3/12, stage 3 (play and menu) 8/8, main menu 3/9. */
    CHECK(sote_on_foot(8, 8, 12, 12) == 1);
    CHECK(sote_on_foot(3, 8, 12, 12) == 0);
    CHECK(sote_on_foot(8, 8, 8, 12) == 0);
    CHECK(sote_on_foot(3, 8, 9, 12) == 0);
    CHECK(sote_on_foot(2, 8, 12, 12) == 0);
}

static void test_parse_float(void) {
    CHECK(near(sote_parse_float("0.15", 1.0f), 0.15f));
    CHECK(near(sote_parse_float("-2", 1.0f), -2.0f));
    CHECK(near(sote_parse_float("", 1.0f), 1.0f));
    CHECK(near(sote_parse_float("abc", 1.0f), 1.0f));
    CHECK(near(sote_parse_float("0.5x", 1.0f), 1.0f));
    CHECK(near(sote_parse_float("inf", 1.0f), 1.0f));
    CHECK(near(sote_parse_float(NULL, 1.0f), 1.0f));
}

static void test_strafe_reconcile(void) {
    sote_strafe_keys visible = {0, 0, 0};
    sote_key_event out[3];
    /* Start strafing left: A down, then left arrow down. */
    CHECK(sote_strafe_reconcile(&visible, sote_strafe_target(1, 0), out) == 2);
    CHECK(out[0].dik == 0x1E && out[0].down == 1 && out[1].dik == 0xCB && out[1].down == 1);
    /* Same target again: nothing to send. */
    CHECK(sote_strafe_reconcile(&visible, sote_strafe_target(1, 0), out) == 0);
    /* Release everything: left arrow up first, then A up. */
    CHECK(sote_strafe_reconcile(&visible, (sote_strafe_keys){0, 0, 0}, out) == 2);
    CHECK(out[0].dik == 0xCB && out[0].down == 0 && out[1].dik == 0x1E && out[1].down == 0);
    /* Switch from left to right while A stays down. */
    sote_strafe_reconcile(&visible, sote_strafe_target(1, 0), out);
    CHECK(sote_strafe_reconcile(&visible, sote_strafe_target(2, 0), out) == 2);
    CHECK(out[0].dik == 0xCB && out[0].down == 0 && out[1].dik == 0xCD && out[1].down == 1);
    CHECK(visible.a == 1 && visible.left == 0 && visible.right == 1);
    CHECK(sote_strafe_reconcile(NULL, sote_strafe_target(1, 0), out) == 0);
}

static void test_parse_aim_mode(void) {
    CHECK(sote_parse_aim_mode("hold", -1) == SOTE_AIM_HOLD);
    CHECK(sote_parse_aim_mode("Toggle", -1) == SOTE_AIM_TOGGLE);
    CHECK(sote_parse_aim_mode("ALWAYS", -1) == SOTE_AIM_ALWAYS);
    CHECK(sote_parse_aim_mode("tog", -1) == -1);
    CHECK(sote_parse_aim_mode("toggles", -1) == -1);
    CHECK(sote_parse_aim_mode("", -1) == -1);
    CHECK(sote_parse_aim_mode(NULL, -1) == -1);
}

static void test_aim_hold(void) {
    sote_aim a = {SOTE_AIM_HOLD, 0, 0, 0, 0};
    sote_key_event out[1];
    CHECK(sote_aim_key(&a, 1, 1) == 1);
    CHECK(sote_aim_reconcile(&a, 1, 0x39, out) == 0);
    CHECK(sote_aim_key(NULL, 1, 1) == 1);
    CHECK(sote_aim_reconcile(NULL, 1, 0x39, out) == 0);
}

static void test_aim_toggle(void) {
    sote_aim a = {SOTE_AIM_TOGGLE, 0, 0, 0, 0};
    sote_key_event out[1];
    CHECK(sote_aim_key(&a, 1, 1) == 0);
    CHECK(sote_aim_reconcile(&a, 1, 0x39, out) == 1 && out[0].dik == 0x39 && out[0].down == 1);
    CHECK(sote_aim_key(&a, 1, 1) == 0); /* key repeat doesn't toggle back */
    CHECK(sote_aim_key(&a, 0, 1) == 0);
    CHECK(sote_aim_reconcile(&a, 1, 0x39, out) == 0);
    CHECK(sote_aim_key(&a, 1, 1) == 0);
    CHECK(sote_aim_key(&a, 0, 1) == 0);
    CHECK(sote_aim_reconcile(&a, 1, 0x39, out) == 1 && out[0].down == 0);
}

static void test_aim_toggle_leaves_foot(void) {
    sote_aim a = {SOTE_AIM_TOGGLE, 0, 0, 0, 0};
    sote_key_event out[1];
    sote_aim_key(&a, 1, 1);
    sote_aim_key(&a, 0, 1);
    sote_aim_reconcile(&a, 1, 0x39, out);
    CHECK(sote_aim_reconcile(&a, 0, 0x39, out) == 1 && out[0].down == 0);
    CHECK(sote_aim_reconcile(&a, 1, 0x39, out) == 0 && a.toggled == 0);
    CHECK(sote_aim_key(&a, 1, 0) == 1); /* menus get the key as is */
    CHECK(sote_aim_reconcile(&a, 1, 0x39, out) == 0);
    CHECK(sote_aim_key(&a, 0, 1) == 1);
}

static void test_aim_always(void) {
    sote_aim a = {SOTE_AIM_ALWAYS, 0, 0, 0, 0};
    sote_key_event out[1];
    CHECK(sote_aim_reconcile(&a, 1, 0x39, out) == 1 && out[0].down == 1);
    CHECK(sote_aim_key(&a, 1, 1) == 0);
    CHECK(sote_aim_key(&a, 0, 1) == 0);
    CHECK(sote_aim_reconcile(&a, 1, 0x39, out) == 0);
    CHECK(sote_aim_reconcile(&a, 0, 0x39, out) == 1 && out[0].down == 0);
}

static void test_move_patches(void) {
    CHECK(sote_move_patch_count == 16);
    for (size_t i = 0; i < sote_move_patch_count; i++) {
        const sote_code_patch *p = &sote_move_patches[i];
        uint8_t out[6];
        CHECK(sote_patch_bytes(p, 0x12345678, out) == p->len);
        if (p->patch_len == 0) {
            CHECK(p->target < SOTE_WALK_VALUES);
            uint8_t stick = p->target == SOTE_WALK_Y ? 0x64 : 0x60;
            CHECK(p->expect[p->len - 4] == stick && p->expect[p->len - 3] == 0x5C && p->expect[p->len - 2] == 0x8A);
            CHECK(out[0] == p->expect[0] && out[p->len - 4] == 0x78 && out[p->len - 1] == 0x12);
        }
        for (size_t j = 0; j < i; j++) {
            CHECK(sote_move_patches[j].addr != p->addr);
        }
    }
}

static void test_patch_bytes(void) {
    uint8_t out[6];
    sote_code_patch jump = {0x1000, {0x75, 0x09}, 2, {0x90, 0x90}, 2, 0};
    CHECK(sote_patch_bytes(&jump, 0, out) == 2 && out[0] == 0x90 && out[1] == 0x90);
    sote_code_patch read = {0x1000, {0xD9, 0x05, 0x60, 0x5C, 0x8A, 0x00}, 6, {0}, 0, SOTE_WALK_X};
    CHECK(sote_patch_bytes(&read, 0xAABBCCDD, out) == 6 && out[0] == 0xD9 && out[1] == 0x05 && out[2] == 0xDD &&
          out[5] == 0xAA);
    sote_code_patch short_read = {0x1000, {0x75, 0x09}, 2, {0}, 0, 0};
    CHECK(sote_patch_bytes(&short_read, 1, out) == 0);
    sote_code_patch too_long = {0x1000, {0}, 7, {0}, 2, 0};
    CHECK(sote_patch_bytes(&too_long, 1, out) == 0);
    sote_code_patch patch_past_len = {0x1000, {0x75, 0x09}, 2, {0x90, 0x90, 0x90}, 3, 0};
    CHECK(sote_patch_bytes(&patch_past_len, 1, out) == 0);
    CHECK(sote_patch_bytes(NULL, 1, out) == 0);
}

static void test_walk_values(void) {
    CHECK(fabsf(sote_walk_y(1, 0) - 0.767f) < 1e-6f);
    CHECK(fabsf(sote_walk_y(0, 1) + 0.767f) < 1e-6f);
    CHECK(sote_walk_y(1, 1) == 0.0f && sote_walk_y(0, 0) == 0.0f);
    CHECK(fabsf(1.7f * sote_walk_y(1, 0) * sote_walk_y(1, 0) - 1.0f) < 0.01f);
    CHECK(fabsf(sote_walk_x(0, 1, 0.5f, 0.2f) - 0.7368f) < 1e-6f);
    CHECK(fabsf(sote_walk_x(1, 0, 0.5f, 0.2f) + 0.7368f) < 1e-6f);
    CHECK(sote_walk_x(1, 1, 0.5f, 0.2f) == 0.5f);
    CHECK(sote_walk_x(0, 0, 0.0f, 0.2f) == 0.2f);
    float x = sote_walk_x(0, 1, 0, 0);
    CHECK(fabsf(4.0f * x * x * x - 1.6f) < 0.01f);
}

static void test_turn_x(void) {
    CHECK(sote_turn_x(0.5f, 0.2f) == 0.5f);
    CHECK(sote_turn_x(0.0f, 0.2f) == 0.2f);
    size_t turns = 0;
    for (size_t i = 0; i < sote_move_patch_count; i++) {
        turns += sote_move_patches[i].patch_len == 0 && sote_move_patches[i].target == SOTE_TURN_X;
    }
    CHECK(turns == 2);
}

static void test_aim_turn(void) {
    CHECK(fabsf(sote_aim_turn(10, 0.05f, 1.0f) - 0.5f) < 1e-6f);
    CHECK(fabsf(sote_aim_turn(-10, 0.05f, 2.0f) + 1.0f) < 1e-6f);
    CHECK(sote_aim_turn(1000, 0.05f, 1.0f) == 1.0f);
    CHECK(sote_aim_turn(-1000, 0.05f, 1.0f) == -1.0f);
    CHECK(sote_aim_turn(0, 0.05f, 1.0f) == 0.0f);
    CHECK(sote_aim_turn(10, NAN, 1.0f) == 0.0f);
}

int main(void) {
    test_move_patches();
    test_patch_bytes();
    test_walk_values();
    test_aim_turn();
    test_turn_x();
    test_parse_aim_mode();
    test_aim_hold();
    test_aim_toggle();
    test_aim_toggle_leaves_foot();
    test_aim_always();
    test_strafe_target();
    test_strafe_target_activate();
    test_translate_activate();
    test_translate_weapon_key();
    test_translate_walk_direct();
    test_wrap_degrees();
    test_turn_heading();
    test_field_address();
    test_swap();
    test_swap_right_edge();
    test_swap_right_reconcile();
    test_level_step();
    test_swap_hold_reconcile();
    test_wheel();
    test_on_foot();
    test_scale_axis();
    test_parse_turn_speed();
    test_parse_float();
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
