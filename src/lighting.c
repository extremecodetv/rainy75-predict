#include "lighting.h"
#include "keys.h"
#include "led_map.h"

/* Default ANSI keymap positions, not strip indices. The port owns chain order. */
int rp_led(char key) {
    static const uint8_t pos[26] = {
        45, 65, 63, 47, 33, 48, 49, 50, 38, 51, 52, 53, 67,
        66, 39, 40, 31, 34, 46, 35, 37, 64, 32, 62, 36, 61,
    };
    if (key == ' ') {
        return rrgb_led_for_position(76);
    }
    if (key == '\t') {
        return rrgb_led_for_position(30);
    }
    if (key >= 'a' && key <= 'z') return rrgb_led_for_position(pos[key-'a']);
    for (unsigned i = 0; i < RP_EXTRA_COUNT; ++i) {
        if (key == rp_extra[i].key) return rrgb_led_for_position(rp_extra[i].position);
    }
    return -1;
}

static struct rrgb rank_color(unsigned rank, uint8_t v) {
    if (rank == 0) return (struct rrgb){0, v, v/3};
    if (rank == 1) return (struct rrgb){v, v/2, 0};
    return (struct rrgb){v/2, 0, v};
}

/* Owned by the RGB thread. Hold the four keycaps while cycling with Fn,
 * then give them a second pulse and fade to black in 720 ms at 50 FPS. */
enum { CUE_FRAMES = 36 };
static bool selected_t9;
static uint8_t cue_left;

void rp_profile_select(bool selected) {
    if (selected == selected_t9) return;
    selected_t9 = selected;
    cue_left = selected ? CUE_FRAMES : 0;
}

void rp_profile_draw(struct rrgb *px, uint16_t n, uint8_t v, bool fn) {
    if (!cue_left || !v) return;
    if (!fn) {
        unsigned age = CUE_FRAMES - cue_left--;
        /* Hold, dip, rebound, then fade. The user's speed setting is unrelated. */
        unsigned gain = 16;
        if (age >= 20) gain = CUE_FRAMES - age;
        else if (age >= 12 && age < 18) gain = 4 + 2 * (age - 12);
        else if (age >= 6 && age < 12) gain = 16 - 2 * (age - 6);
        v = (v * gain) >> 4;
    }
    /* 9 is position 24 on the number row. Tab and Space have separate meanings. */
    for (unsigned i = 0; i < RP_TOP; i++) {
        int led = rp_led("gpt"[i]);
        if (led >= 0 && led < n) px[led] = rank_color(i, v);
    }
    int nine = rrgb_led_for_position(24);
    if (nine >= 0 && nine < n) px[nine] = (struct rrgb){0, v, v};
}

void rp_paint(struct rrgb *px, uint16_t n, uint8_t v, struct rp_frame frame) {
    if (!v || frame.mode == RP_DARK) {
        return;
    }
    /* Real hints and the Shift toggle always take priority over the cue. */
    cue_left = 0;
    if (frame.mode == RP_ON || frame.mode == RP_OFF) {
        int led = rp_led(' ');
        if (led >= 0 && led < n) {
            px[led] = frame.mode == RP_ON ? (struct rrgb){0, v, v} : (struct rrgb){v, 0, 0};
        }
        return;
    }
    for (uint16_t i = 0; i < n; ++i) {
        px[i].r >>= 3;
        px[i].g >>= 3;
        px[i].b >>= 3;
    }
    for (int i = 0; i < RP_TOP; ++i) {
        int led = rp_led(frame.hint.letter[i]);
        if (led >= 0 && led < n) {
            px[led] = rank_color(i, v);
        }
    }
    if (frame.tab) {
        int led = rp_led('\t');
        if (led >= 0 && led < n) {
            px[led] = (struct rrgb){0, v, v};
        }
    }
}
