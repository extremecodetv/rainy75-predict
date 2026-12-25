/* Exercise the real key listener, suggestion gate and LED hook without a host.
 * The worker is stepped synchronously. Model accuracy is covered by test.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "session.h"
#include "engine.h"
#include "effects.h"
#include "overlay.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "adapter.c:%d: %s\n", __LINE__, #expr); exit(1); \
} } while (0)

enum zmk_transport { ZMK_TRANSPORT_NONE, ZMK_TRANSPORT_USB, ZMK_TRANSPORT_BLE };
struct zmk_endpoint_instance {
    enum zmk_transport transport;
    struct { int profile_index; } ble;
};
struct zmk_keycode_state_changed {
    uint32_t keycode, usage_page;
    bool state;
    uint8_t implicit_modifiers, explicit_modifiers;
};
typedef struct zmk_keycode_state_changed zmk_event_t;
static struct zmk_endpoint_instance endpoint;
static int profile, lookups;
static bool usb_ready, suspended, pairing, direct, suppress, caps;
static uint32_t now;
static struct rrgb pixels[83];
#define zmk_endpoint_get_selected() endpoint
#define zmk_ble_active_profile_index() profile
#define zmk_usb_is_hid_ready() usb_ready
#define zmk_usb_get_status() suspended
#define USB_DC_SUSPEND 1
#define zmk_ble_passkey_entry_active() pairing
#define zmk_hid_get_explicit_mods() 0
#define zmk_hid_indicators_get_current_profile() caps
#define HID_USAGE_LED_CAPS_LOCK 2
#define HID_USAGE_KEY 7
#define BIT(n) (1u << (n))
#define as_zmk_keycode_state_changed(eh) (eh)
#define ZMK_EV_EVENT_BUBBLE 0
#define ZMK_LISTENER(...)
#define ZMK_SUBSCRIPTION(...)
typedef int atomic_t, k_spinlock_key_t, k_timeout_t;
struct k_spinlock { int unused; };
#define atomic_get(x) (*(x))
#define atomic_set(x, v) (*(x) = (v))
#define k_spin_lock(l) ((void)(l), 0)
#define k_spin_unlock(l, key) ((void)(key))
#define K_SEM_DEFINE(name, ...) int name
#define k_sem_give(s) ((void)(s))
#define k_sem_take(s, t) ((void)(t), (void)(s), abort())
static uint32_t k_uptime_get_32(void) { return now; }
#define K_MSEC(t) ((k_timeout_t)(t))
#define K_FOREVER (-1)
#define K_THREAD_DEFINE(name, size, fn, ...) static void (*const name)(void *, void *, void *) = fn
#include "../src/adapter.c"

uint32_t rrgb_param_get(uint8_t p) { return p == RRGB_P_VAL ? 200 : 1; }
const char *rrgb_effect_name(uint8_t idx) { return "gpt-t9"; }
uint32_t rrgb_now(void) { return now; }
bool rrgb_host_active(void) { return direct; }
bool rrgb_overlay_key_reactive(uint32_t pos, uint32_t tick) { return !suppress; }
const float *rp_scores(void) { return NULL; }
unsigned rp_complete(const char *prefix, uint8_t len, const float *scores, char *out,
                     bool (*cancel)(void)) {
    CHECK(!cancel() && len == 4 && !strcmp(prefix, "ghbd"));
    ++lookups;
    strcpy(out, "tn");
    return 2;
}

static void key(uint32_t code, bool down) {
    zmk_event_t ev = {.usage_page = HID_USAGE_KEY, .keycode = code, .state = down};
    CHECK(observe(&ev) == ZMK_EV_EVENT_BUBBLE);
}

static void toggle(void) {
    key(0xe1, true); key(0xe5, true);
    key(0xe1, false); key(0xe5, false);
}

static void render(void) {
    memset(pixels, 0, sizeof pixels);
    rp_render_hints(pixels, 83, now, 32); /* Effective battery limit, RGB setting is 200. */
}

static void type_prefix(void) {
    toggle();
    CHECK(session.enabled);
    render();
    CHECK(pixels[rp_led(' ')].g == 32);
    struct rp_job job = {0};
    for (const char *p = "ghbd"; *p; ++p) {
        key(4 + *p - 'a', true);
        key(4 + *p - 'a', false);
        job = rp_take(&session);
        CHECK(job.key == *p);
    }
    rp_publish(&session, job, (struct rp_hint){{'t', 'k', 's'}}, now);
    now += RP_PAUSE_MS;
    consider(job);
    render();
    CHECK(pixels[rp_led('t')].g == 32 && pixels[rp_led('k')].r == 32 &&
           pixels[rp_led('s')].b == 32);
}

int main(void) {
    CHECK(rp_worker == infer);
    char out[RP_SUFFIX_MAX + 1];
    toggle();
    CHECK(!session.enabled);
    endpoint.transport = ZMK_TRANSPORT_BLE;
    suspended = true;
    type_prefix();
    CHECK(!lookups && !session.offered && !pixels[rp_led('\t')].g && !rp_accept(out));
    now += RP_HINT_MS;
    render();
    CHECK(!pixels[rp_led('t')].g);

    observe(NULL); /* Endpoint, profile, auth, USB or layer event. */
    CHECK(!session.enabled && !session.length);
    suspended = false;
    usb_ready = true;
    type_prefix(); /* Connected cable, BLE output. */
    CHECK(!lookups && !can_offer() && !pixels[rp_led('\t')].g);
    ++profile;
    render();
    CHECK(!pixels[rp_led('t')].g);
    observe(NULL);
    endpoint.ble.profile_index = profile;
    pairing = true; toggle(); CHECK(!session.enabled);
    pairing = false; suppress = true; toggle(); CHECK(!session.enabled);
    suppress = false; direct = true; toggle(); CHECK(!session.enabled);
    direct = false;
    endpoint.transport = ZMK_TRANSPORT_USB;
    suspended = true; toggle(); CHECK(!session.enabled);
    suspended = false;
    type_prefix();
    CHECK(lookups == 1 && session.shown && pixels[rp_led('\t')].g);
    endpoint.transport = ZMK_TRANSPORT_BLE; /* Even before the event, never accept. */
    CHECK(!rp_accept(out));
    render();
    CHECK(!session.shown && !pixels[rp_led('\t')].g);
    observe(NULL);
    CHECK(!session.offered && !session.enabled);
    endpoint.transport = ZMK_TRANSPORT_USB;
    type_prefix();
    CHECK(lookups == 2 && rp_accept(out) == 2 && !strcmp(out, "tn"));
    puts("Adapter passed: BLE hints only, capped LEDs, USB completion, profile and auth reset");
    return 0;
}
