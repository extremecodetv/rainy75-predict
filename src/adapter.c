#include <zephyr/kernel.h>
#include <string.h>
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/ble_auth_state_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/hid.h>
#include <zmk/hid_indicators.h>
#include <zmk/usb.h>
#include "engine.h"
#include "effects.h"
#include "overlay.h"
#include "session.h"
#include "tab.h"
#ifdef CONFIG_RAINY75_RF_24G
#include "rf_24g/zmk_24g.h"
#endif

static struct rp_session session;
static struct k_spinlock lock;
static K_SEM_DEFINE(wake, 0, 1);
static atomic_t failed;

/* Bind the whole typing context, including a queued suffix, to one host.
 * The RF driver can take ownership without a ZMK endpoint change. */
struct route {
    enum rp_output output;
    uint32_t peer;
};
static struct route origin;
enum { RP_DELIVERY_MS = 1200 };
static uint32_t delivery_token, delivery_started;

static bool same_route(struct route a, struct route b) {
    return a.output == b.output && a.peer == b.peer;
}

/* Called under lock, even if rp_take_offer already emptied the session. */
static bool stop_input(void) {
    ++delivery_token;
    origin = (struct route){0};
    return rp_stop(&session);
}

#ifdef CONFIG_RAINY75_RF_24G
static atomic_t rf_state;

/* The dongle takes over HID without changing ZMK's selected endpoint. The
 * staged driver calls this on mode changes, including pairing and re-pairing. */
void rp_rf_changed(uint8_t state) {
    k_spinlock_key_t key = k_spin_lock(&lock);
    bool signal = stop_input();
    atomic_set(&rf_state, state);
    k_spin_unlock(&lock, key);
    if (signal) k_sem_give(&wake);
}
#endif

static bool gpt_t9(void) {
    const char *name = rrgb_effect_name(rrgb_param_get(RRGB_P_EFFECT));
    return name && strcmp(name, "gpt-t9") == 0;
}

static bool predictions_selected(void) {
    return rrgb_param_get(RRGB_P_ON) && !rrgb_host_active() && gpt_t9();
}

/* The RGB thread can stop rendering when the user turns the lights off.
 * Invalidate outstanding work on the settings change itself, even if the
 * user switches back before the next frame. */
void rp_lighting_changed(void) {
    if (predictions_selected()) return;
    k_spinlock_key_t key = k_spin_lock(&lock);
    bool signal = stop_input();
    k_spin_unlock(&lock, key);
    if (signal) k_sem_give(&wake);
}

/* A cable can power the keyboard while it types wirelessly. */
static struct route selected_route(void) {
    const struct route none = {0};
    if (atomic_get(&failed) || !predictions_selected() || zmk_ble_passkey_entry_active())
        return none;

#ifdef CONFIG_RAINY75_RF_24G
    /* Block both directions of a handover until the driver reports its state. */
    int state = atomic_get(&rf_state);
    if (rf24g_is_enabled()) {
        if (state != RRGB_RF24G_ACTIVE) return none;
        return (struct route){RP_RF, rf24g_get_pair_id()};
    }
    if (state != RRGB_RF24G_OFF) return none;
#endif

    struct zmk_endpoint_instance ep = zmk_endpoint_get_selected();
    if (ep.transport == ZMK_TRANSPORT_BLE &&
        ep.ble.profile_index == zmk_ble_active_profile_index())
        return (struct route){RP_BLE, ep.ble.profile_index};
    if (ep.transport == ZMK_TRANSPORT_USB && zmk_usb_is_hid_ready() &&
        zmk_usb_get_status() != USB_DC_SUSPEND) return (struct route){RP_USB, 0};
    return none;
}

static int observe(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *k = as_zmk_keycode_state_changed(eh);
    struct route route = k ? selected_route() : (struct route){0};
    bool allow = route.output != RP_NONE &&
                 rrgb_overlay_key_reactive(0, rrgb_now());
    uint8_t mods = allow ? zmk_hid_get_explicit_mods() | k->implicit_modifiers |
                           k->explicit_modifiers : 0;
    bool signal;
    k_spinlock_key_t key = k_spin_lock(&lock);
    if (!allow) {
        signal = stop_input();
    } else {
        signal = false;
        if (!same_route(origin, route)) signal = stop_input();
        origin = route;
        if (k->state) ++delivery_token;
        uint32_t hid = k->usage_page == HID_USAGE_KEY ? k->keycode : 0;
        signal |= rp_input(&session, hid, mods, k->state, k_uptime_get_32());
    }
    k_spin_unlock(&lock, key);
    if (signal) {
        k_sem_give(&wake);
    }
    return ZMK_EV_EVENT_BUBBLE;
}
ZMK_LISTENER(rp_events, observe);
ZMK_SUBSCRIPTION(rp_events, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(rp_events, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(rp_events, zmk_usb_conn_state_changed);
ZMK_SUBSCRIPTION(rp_events, zmk_endpoint_changed);
ZMK_SUBSCRIPTION(rp_events, zmk_ble_active_profile_changed);
ZMK_SUBSCRIPTION(rp_events, zmk_ble_auth_state_changed);

static bool can_offer(struct route route) {
    if (!rrgb_param_get(RRGB_P_VAL) || !rrgb_overlay_key_reactive(0, rrgb_now())) return false;
#ifdef CONFIG_RAINY75_RF_24G
    /* RF has its own Caps Lock indicator, independent of the USB host. */
    if (route.output == RP_RF) return rp_rf_ready();
#endif
    if (route.output == RP_NONE ||
        (zmk_hid_indicators_get_current_profile() & BIT(HID_USAGE_LED_CAPS_LOCK - 1))) return false;
    return route.output == RP_USB || (route.output == RP_BLE && rp_ble_ready());
}

unsigned rp_accept(char *out, struct rp_delivery *delivery) {
    struct route route = selected_route();
    if (!can_offer(route)) return 0;
    k_spinlock_key_t key = k_spin_lock(&lock);
    uint32_t now = k_uptime_get_32();
    unsigned n = same_route(route, origin) ? rp_take_offer(&session, out, now) : 0;
    if (n) {
        delivery_started = now;
        *delivery = (struct rp_delivery){route.output, ++delivery_token};
    }
    k_spin_unlock(&lock, key);
    if (n) k_sem_give(&wake);
    return n;
}

bool rp_delivery_valid(uint32_t token) {
    struct route route = selected_route();
    if (!rp_keyboard_idle() || !can_offer(route)) return false;
    k_spinlock_key_t key = k_spin_lock(&lock);
    bool valid = token == delivery_token && same_route(origin, route) &&
                 k_uptime_get_32() - delivery_started < RP_DELIVERY_MS;
    k_spin_unlock(&lock, key);
    return valid;
}

/* The model worker owns this snapshot. Key events can invalidate its ticket
 * between dictionary blocks and between speculative model steps. */
static struct rp_job running;

static bool cancelled(void) {
    struct route route = selected_route();
    k_spinlock_key_t key = k_spin_lock(&lock);
    bool stale = !same_route(route, origin) || !rp_eligible(&session, running, k_uptime_get_32());
    k_spin_unlock(&lock, key);
    return stale;
}

static void consider(struct rp_job job) {
    if (job.key == ' ') return;
    running = job;
    char prefix[RP_PREFIX_MAX + 1], suffix[RP_SUFFIX_MAX + 1];
    uint8_t length;
    for (;;) {
        k_spinlock_key_t key = k_spin_lock(&lock);
        uint32_t now = k_uptime_get_32();
        if (!rp_eligible(&session, job, now)) {
            k_spin_unlock(&lock, key);
            return;
        }
        uint32_t age = now - session.last;
        if (age >= RP_PAUSE_MS) {
            length = session.length;
            memcpy(prefix, session.prefix, length + 1);
            k_spin_unlock(&lock, key);
            break;
        }
        k_spin_unlock(&lock, key);
        k_sem_take(&wake, K_MSEC(RP_PAUSE_MS - age));
    }
    if (cancelled() || !can_offer(selected_route())) return;
    unsigned n = rp_complete(prefix, length, rp_scores(), suffix, cancelled);
    if (n && !cancelled() && can_offer(selected_route())) {
        k_spinlock_key_t key = k_spin_lock(&lock);
        rp_offer(&session, job, suffix, n, k_uptime_get_32());
        k_spin_unlock(&lock, key);
    }
}

/* The only thread that touches the floating-point engine and its scratch buffers. */
static void infer(void *a, void *b, void *c) {
    /* A USB or BLE event can change generation before the first key. Keep all
     * model operations, including the first ILM clear, off the boot path. */
    bool initialized = false;
    uint32_t generation = 0;
    k_sem_take(&wake, K_FOREVER);
    for (;;) {
        k_spinlock_key_t key = k_spin_lock(&lock);
        struct rp_job job = rp_take(&session);
        k_spin_unlock(&lock, key);

        if (initialized && generation != job.generation) {
            rp_reset();
        }
        generation = job.generation;
        if (!job.key) {
            k_sem_take(&wake, K_FOREVER);
            continue;
        }
        if (!initialized) {
            if (!rp_init() || !rp_words_init()) {
                atomic_set(&failed, 1);
                key = k_spin_lock(&lock);
                rp_stop(&session);
                k_spin_unlock(&lock, key);
                return;
            }
            initialized = true;
        }
        struct rp_hint hint = rp_next(job.key);
        key = k_spin_lock(&lock);
        rp_publish(&session, job, hint, k_uptime_get_32());
        k_spin_unlock(&lock, key);
        consider(job);
    }
}
K_THREAD_DEFINE(rp_worker, 3072, infer, NULL, NULL, NULL, 12, 0, 0);

/* The staged engine supplies the effective brightness, including its battery
 * cap and idle/fade policy. Functional indicators are drawn afterwards. */
void rp_render_hints(struct rrgb *px, uint16_t n, uint32_t tick, uint8_t brightness) {
    rp_profile_select(gpt_t9());
    if (!brightness || !rrgb_overlay_key_reactive(0, tick)) return;
    k_spinlock_key_t key = k_spin_lock(&lock);
    bool active = session.frame.mode != RP_DARK;
    bool offered = session.frame.tab;
    k_spin_unlock(&lock, key);
    if (!active) return;
    struct route route = selected_route();
    bool show_tab = offered && can_offer(route);
    key = k_spin_lock(&lock);
    bool current = same_route(route, origin) && route.output != RP_NONE;
    struct rp_frame frame = rp_render_frame(&session, k_uptime_get_32(), current && show_tab);
    k_spin_unlock(&lock, key);
    if (current) rp_paint(px, n, brightness, frame);
}
