/* Exercise the staged Fn layer and status overlays with the real ANSI LED map. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lighting.h"
#include "overlay.h"
#include "ble_status.h"

static struct rrgb px[83];
static uint32_t tick = 1000;

static void draw(bool selected, uint8_t level) {
    memset(px, 0, sizeof px);
    rp_profile_select(selected);
    rrgb_overlay_render(px, 83, tick++, level);
}

static void check_cue(uint8_t v) {
    assert(px[50].g == v && px[50].b == v/3); /* G follows the Page Up detour. */
    assert(px[40].r == v && px[40].g == v/2); /* P */
    assert(px[35].r == v/2 && px[35].b == v); /* T */
    assert(px[24].g == v && px[24].b == v);   /* 9 */
    assert(!px[30].g && !px[75].g);           /* Tab and Space stay dark. */
}

int main(void) {
    rrgb_overlay_init(false);
    rrgb_overlay_set_fn(true);
    uint32_t mask[RRGB_FN_MASK_WORDS] = {0};
    mask[1] = 1u << (43 - 32); /* Backslash */
    rrgb_overlay_set_fn_keys(mask);
    draw(false, 32);
    check_cue(0);
    for (int i = 0; i < 80; i++) {
        draw(true, 32);
        check_cue(32);
        assert(px[43].r == 255);
    }
    rrgb_overlay_set_fn(false);
    for (int i = 0; i < 36; i++) {
        draw(true, 32);
        assert(px[50].g && px[50].g <= 32);
        if (i == 0 || i == 18) check_cue(32);
        if (i == 12) check_cue(8);
        if (i == 35) check_cue(2);
    }
    draw(true, 32);
    check_cue(0);
    rrgb_overlay_set_fn(true);
    draw(true, 32);
    check_cue(0);
    draw(false, 32);
    draw(true, 32);
    check_cue(32);
    draw(false, 32);
    check_cue(0);
    rrgb_overlay_set_fn(false);
    draw(true, 0);
    check_cue(0);
    draw(true, 16);
    check_cue(16);
    rp_paint(px, 83, 16, (struct rp_frame){.mode = RP_PREDICTION, .hint = {{'a', 'b', 'c'}}});
    draw(true, 16);
    check_cue(0);
    draw(false, 32);
    rp_profile_select(true);
    rp_paint(px, 83, 32, (struct rp_frame){.mode = RP_PREDICTION,
             .hint = {{'t', 'g', 'p'}}, .tab = true});
    rp_profile_draw(px, 83, 32, false);
    assert(px[35].g == 32 && px[50].r == 32 && px[40].b == 32);
    assert(px[30].g == 32 && px[30].b == 32 && !px[24].b);
    draw(false, 32);
    rrgb_overlay_init(true);
    rrgb_ble_event(RRGB_BLE_EV_PASSKEY_REQ, 0, 0, tick);
    assert(rrgb_overlay_suppress_effect(tick));
    draw(true, 32);
    assert(!px[50].g && !px[40].r && !px[35].b);
    puts("GPT-T9 selection cue passed");
    return 0;
}
