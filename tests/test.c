#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "session.h"
#include "keys.h"
#include "model.h"

void test_completion(void);

static void test_session(void) {
    struct rp_session s = {0};
    assert(!rp_stop(&s));
    assert(rp_frame_get(&s, 601).mode == RP_DARK);
    assert(rp_input(&s, 4, 2, true, 800));
    assert(rp_input(&s, 5, 0, true, 810));
    struct rp_job a = rp_take(&s), b = rp_take(&s);
    assert(a.key == 'a' && b.key == 'b');
    struct rp_hint hint = {{'e', 'i', 'g'}};
    rp_publish(&s, a, hint, 830);
    assert(s.frame.mode == RP_DARK);
    rp_publish(&s, b, hint, 850);
    assert(rp_frame_get(&s, 2309).mode == RP_PREDICTION);
    assert(rp_frame_get(&s, 2310).mode == RP_DARK);
    assert(rp_input(&s, 42, 0, true, 2400)); /* Backspace */
    assert(s.generation != b.generation && s.frame.mode == RP_DARK);
    assert(rp_input(&s, 0x2c, 0, true, 2401));
    b = rp_take(&s);
    assert(b.key == ' ');
    assert(rp_stop(&s)); /* Simulate an endpoint or authentication event mid-inference. */
    rp_publish(&s, b, hint, 2402);
    assert(s.frame.mode == RP_DARK && !s.has_context);

    assert(rp_input(&s, 4, 0, true, 2500));
    a = rp_take(&s);
    assert(rp_input(&s, 6, 1, true, 2501)); /* Ctrl+C */
    rp_publish(&s, a, hint, 2502);
    assert(s.frame.mode == RP_DARK && !rp_take(&s).key);
    for (int i = 0; i < RP_QUEUE; ++i) {
        assert(rp_input(&s, 6, 0, true, 2600 + i));
    }
    uint32_t epoch = s.generation;
    assert(rp_input(&s, 7, 0, true, 2700));
    assert(s.generation != epoch && rp_take(&s).key == 'd' && !rp_take(&s).key);
    assert(!rp_input(&s, 0xe5, 0, true, 2800));
    assert(!rp_input(&s, 0xe1, 0x20, true, 2800));
    assert(!rp_input(&s, 0xe1, 0x22, true, 2800));
    assert(s.shifts == 3 && s.frame.mode == RP_DARK && !strcmp(s.prefix, "d"));
    assert(!rp_input(&s, 0xe1, 0, false, 2801));
    assert(!rp_input(&s, 0xe5, 0, false, 2801));
    assert(!s.shifts && rp_stop(&s));
    /* A long pause across the 32-bit uptime wrap expires only the LEDs. */
    uint32_t start = UINT32_MAX - 100;
    assert(rp_input(&s, 4, 0, true, start));
    a = rp_take(&s);
    rp_publish(&s, a, hint, start);
    assert(rp_render_frame(&s, start + 30000, false).mode == RP_DARK);
    assert(s.frame.mode == RP_DARK && !strcmp(s.prefix, "a"));
    assert(rp_input(&s, 5, 0, true, start + 60000));
    b = rp_take(&s);
    assert(a.generation == b.generation && b.key == 'b' && !strcmp(s.prefix, "ab"));
    rp_publish(&s, b, hint, start + 60001);
    assert(rp_frame_get(&s, start + 60002).mode == RP_PREDICTION);
}

static void test_offer(void) {
    uint32_t t = UINT32_MAX - 100;
    struct rp_session s = {0};
    struct rp_job job = {0};
    rp_reset();
    for (const char *p = "see you tomo"; *p; ++p) {
        assert(rp_input(&s, rp_key_hid(*p), 0, true, t));
        job = rp_take(&s);
        rp_publish(&s, job, rp_next(job.key), t);
    }
    assert(s.length == 4 && !strcmp(s.prefix, "tomo"));
    char out[RP_SUFFIX_MAX + 1], suffix[RP_SUFFIX_MAX + 1];
    unsigned n = rp_complete(s.prefix, s.length, rp_scores(), suffix, NULL);
    assert(n == 4 && !strcmp(suffix, "rrow"));
    assert(!rp_offer(&s, job, suffix, n, t + RP_PAUSE_MS - 1));
    assert(!rp_offer(&s, job, suffix, n, t + RP_HINT_MS));
    t += RP_PAUSE_MS;
    assert(!rp_offer(&s, job, "a\n", 2, t));
    assert(!rp_offer(&s, job, "a ", 2, t));
    assert(!rp_offer(&s, job, "a/", 2, t));
    struct rp_session extra = s;
    assert(rp_offer(&extra, job, ",.", 2, t));
    assert(rp_render_frame(&extra, t, true).tab);
    assert(rp_take_offer(&extra, out, t) == 2 && !strcmp(out, ",."));
    assert(!rp_offer(&s, job, suffix, RP_SUFFIX_MAX + 1, t));
    assert(rp_offer(&s, job, suffix, n, t));
    assert(!rp_take_offer(&s, out, t));
    assert(!rp_render_frame(&s, t, false).tab && !rp_take_offer(&s, out, t));
    struct rp_frame frame = rp_render_frame(&s, t, true);
    assert(frame.tab && frame.hint.letter[0] == 'r');
    struct rrgb px[81] = {{0}};
    rp_paint(px, 81, 200, frame);
    assert(px[30].g == 200 && px[30].b == 200 && px[34].g == 200);
    unsigned lit = 0;
    for (unsigned i = 0; i < 81; ++i) lit += !!(px[i].r | px[i].g | px[i].b);
    assert(lit == 4);
    struct rp_session copy = s;
    assert(!rp_take_offer(&copy, out, t + RP_FRAME_MS));
    uint32_t deadline = s.last + RP_TAB_MS;
    assert(rp_render_frame(&copy, deadline - 1, true).tab);
    assert(!rp_take_offer(&copy, out, deadline));
    assert(rp_frame_get(&copy, deadline).mode == RP_DARK);
    assert(!rp_render_frame(&copy, deadline, true).tab);
    assert(!copy.shown && !copy.offered && !copy.suffix[0] && !strcmp(copy.prefix, "tomo"));
    const unsigned cancel[] = {4, 0x2c, 0x2a, 0x29, 0xe0, 0xe1, 0x2b, 0x28, 0x33, 0x37};
    for (unsigned i = 0; i < sizeof cancel / sizeof *cancel; ++i) {
        copy = s;
        rp_input(&copy, cancel[i], 0, true, t);
        assert(!rp_take_offer(&copy, out, t));
        assert(!rp_offer(&copy, job, suffix, n, t));
    }
    copy = s;
    rp_stop(&copy);
    assert(!rp_take_offer(&copy, out, t) && !copy.prefix[0] && !copy.suffix[0]);
    assert(rp_take_offer(&s, out, t + 10) == 4 && !strcmp(out, "rrow"));
    assert(!rp_take_offer(&s, out, t + 11) && !s.has_context && !s.length);
    assert(!rp_offer(&s, job, suffix, n, t + 12));
    printf("Offer: see you tomo + Tab -> see you tomo%s\n", out);

    for (int i = 0; i < RP_PREFIX_MAX + 5; ++i) {
        assert(rp_input(&s, 4, 0, true, t));
        job = rp_take(&s);
    }
    assert(!rp_eligible(&s, job, t));
    assert(rp_input(&s, 0x2c, 0, true, t) && !s.length && !s.prefix[0]);
}

static void test_ru_offer(void) {
    struct rp_session s = {0};
    struct rp_job job = {0};
    uint32_t t = 0;
    rp_reset();
    for (const char *p = "rjvgm"; *p; ++p) {
        t += 50;
        assert(rp_input(&s, rp_key_hid(*p), 0, true, t));
        job = rp_take(&s);
        rp_publish(&s, job, rp_next(job.key), t);
    }
    char out[RP_SUFFIX_MAX + 1], suffix[RP_SUFFIX_MAX + 1];
    unsigned n = rp_complete(s.prefix, s.length, rp_scores(), suffix, NULL);
    assert(n == 4 && !strcmp(suffix, ".nth"));
    t += RP_PAUSE_MS;
    assert(rp_offer(&s, job, suffix, n, t));
    assert(!rp_take_offer(&s, out, t));
    assert(rp_render_frame(&s, t, true).tab);
    assert(rp_take_offer(&s, out, t) == n && !strcmp(out, ".nth"));
    assert(!s.length && !s.offered);
    printf("Offer: rjvgm + Tab -> rjvgm%s\n", out);
}

static void test_keys(void) {
    static const char keys[] = "`[];',.";
    static const uint8_t hid[] = {0x35, 0x2f, 0x30, 0x33, 0x34, 0x36, 0x37};
    static const uint8_t symbol[] = {15, 13, 14, 3, 10, 12, 11};
    static const uint8_t led[] = {15, 41, 42, 55, 56, 67, 68};
    struct rp_session s = {0};
    for (unsigned i = 0; i < sizeof hid; ++i) {
        assert(rp_key_hid(keys[i]) == hid[i] && rp_key_from_hid(hid[i]) == keys[i]);
        assert(rp_symbol(keys[i]) == symbol[i] && rp_key_from_symbol(symbol[i]) == keys[i]);
        assert(rp_led(keys[i]) == led[i]);
        assert(rp_input(&s, hid[i], 0, true, 1));
        assert(rp_take(&s).key == keys[i]);
    }
    assert(!strcmp(s.prefix, keys));
    assert(rp_input(&s, 0x2f, 2, true, 2));
    assert(!s.length && !rp_take(&s).key);
    assert(!rp_input(&s, 0xe5, 0, true, 3));
    assert(rp_input(&s, 0x35, 0, true, 4));
    assert(!s.length && !rp_take(&s).key);
    assert(!rp_input(&s, 0xe5, 0, false, 5));
    assert(rp_input(&s, 0x36, 1, true, 6));
    assert(!s.length && !rp_take(&s).key);
    assert(!rp_key_from_hid(0x135) && !rp_key_hid('/') && !rp_symbol('!'));
    assert(!rp_key_from_symbol(0) && !rp_key_from_symbol(MS_SYMBOLS));
    assert(rp_symbol(' ') == 9 && rp_key_from_symbol(9) == ' ');
    unsigned valid = 0;
    for (unsigned i = 0; i <= 255; ++i) {
        char key = rp_key_from_hid(i);
        if (!key) continue;
        assert(rp_key_hid(key) == i && rp_key_from_symbol(rp_symbol(key)) == key);
        ++valid;
    }
    assert(valid == 34);
}

static void test_map(void) {
    bool used[81] = {0};
    for (unsigned symbol = 0; symbol < MS_SYMBOLS; ++symbol) {
        char c = rp_key_from_symbol(symbol);
        if (!c || c == ' ') continue;
        int i = rp_led(c);
        assert(i >= 0 && i < 81 && !used[i]);
        used[i] = true;
    }
    assert(rp_led('a') == 46 && rp_led('z') == 60 && rp_led(' ') == 75);
    assert(rp_led('!') == -1);
    struct rrgb px[81] = {{0}};
    struct rp_frame frame = {RP_PREDICTION, {{'e', 'i', 'g'}}, true};
    rp_paint(px, 81, 120, frame);
    assert(px[33].g == 120 && px[38].r == 120 && px[50].b == 120);
    assert(!px[75].r && !px[75].g && !px[75].b);
    assert(rp_led('\t') == 30 && px[30].g == 120 && px[30].b == 120);
    rp_paint(px, 1, 60, frame);
    assert(px[33].g == 120);
}

static struct rp_hint replay(const char *text) {
    struct rp_session s = {0};
    rp_reset();
    for (const char *p = text; *p; ++p) {
        uint32_t code = rp_key_hid(*p);
        assert(rp_input(&s, code, 0, true, 1));
        struct rp_job job = rp_take(&s);
        assert(job.key == *p);
        rp_publish(&s, job, rp_next(job.key), 2);
    }
    struct rp_frame frame = rp_frame_get(&s, 2);
    assert(frame.mode == RP_PREDICTION);
    const char *top = frame.hint.letter;
    printf("%-22s -> %.3s   LEDs %d, %d, %d\n", text, top,
           rp_led(top[0]), rp_led(top[1]), rp_led(top[2]));
    return frame.hint;
}

int main(void) {
    test_session();
    test_keys();
    test_map();
    assert(rp_init());
    test_completion();
    test_offer();
    test_ru_offer();
    struct rp_hint first = replay("the keyboard fix");
    assert(memcmp(first.letter, "ibe", RP_TOP) == 0);
    assert(!memcmp(replay("see you tomo").letter, "run", RP_TOP));
    assert(!memcmp(replay("ghbd").letter, "tks", RP_TOP));
    assert(!memcmp(replay("ghbdt").letter, "nph", RP_TOP));
    assert(!memcmp(replay("hello world ghbd").letter, "tkh", RP_TOP));
    assert(!memcmp(replay("ghbdtn hello worl").letter, "dei", RP_TOP));
    replay("`[];',.");
    assert(replay("hello worl").letter[0] == 'd');
    struct rp_hint second = replay("the keyboard fix");
    assert(memcmp(&first, &second, sizeof first) == 0);
    assert(rp_next('3').letter[0] == 0 && ms_length() == 0);
    for (unsigned i = 0; i < MS_CONTEXT - 1; ++i) {
        rp_next('a');
    }
    assert(ms_length() == MS_CONTEXT);
    rp_next('b');
    assert(ms_length() == 2);
    puts("Model, session and LED checks passed.");
    return 0;
}
