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

void rp_paint(struct rrgb *px, uint16_t n, uint8_t v, struct rp_frame frame) {
    if (!v || frame.mode == RP_DARK) {
        return;
    }
    if (frame.mode == RP_ON || frame.mode == RP_OFF) {
        int led = rp_led(' ');
        if (led >= 0 && led < n) {
            px[led] = frame.mode == RP_ON ? (struct rrgb){0, v, v} : (struct rrgb){v, 0, 0};
        }
        return;
    }
    const struct rrgb colors[RP_TOP] = {{0, v, v/3}, {v, v/2, 0}, {v/2, 0, v}};
    for (uint16_t i = 0; i < n; ++i) {
        px[i].r >>= 3;
        px[i].g >>= 3;
        px[i].b >>= 3;
    }
    for (int i = 0; i < RP_TOP; ++i) {
        int led = rp_led(frame.hint.letter[i]);
        if (led >= 0 && led < n) {
            px[led] = colors[i];
        }
    }
    if (frame.tab) {
        int led = rp_led('\t');
        if (led >= 0 && led < n) {
            px[led] = (struct rrgb){0, v, v};
        }
    }
}
