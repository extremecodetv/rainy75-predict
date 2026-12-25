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

#ifdef CONFIG_RAINY75_RF_24G
static atomic_t rf_state;

/* The dongle takes over HID without changing ZMK's selected endpoint. The
 * staged driver calls this on mode changes, including pairing and re-pairing. */
void rp_rf_changed(uint8_t state) {
    k_spinlock_key_t key = k_spin_lock(&lock);
    bool signal = rp_stop(&session);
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
    bool signal = rp_stop(&session);
    k_spin_unlock(&lock, key);
    if (signal) k_sem_give(&wake);
}

enum rp_hint_mode { RP_NO_HINTS, RP_USB_COMPLETION, RP_LETTERS_ONLY };

/* A cable can power the keyboard while it types wirelessly. */
static enum rp_hint_mode hint_mode(void) {
    if (atomic_get(&failed) || !predictions_selected() || zmk_ble_passkey_entry_active())
        return RP_NO_HINTS;

#ifdef CONFIG_RAINY75_RF_24G
    /* Block both directions of a handover until the driver reports its state. */
    int state = atomic_get(&rf_state);
    if (rf24g_is_enabled()) {
        return state == RRGB_RF24G_ACTIVE ? RP_LETTERS_ONLY : RP_NO_HINTS;
    }
    if (state != RRGB_RF24G_OFF) return RP_NO_HINTS;
#endif

    struct zmk_endpoint_instance ep = zmk_endpoint_get_selected();
    if (ep.transport == ZMK_TRANSPORT_BLE &&
        ep.ble.profile_index == zmk_ble_active_profile_index()) return RP_LETTERS_ONLY;
    if (ep.transport == ZMK_TRANSPORT_USB && zmk_usb_is_hid_ready() &&
        zmk_usb_get_status() != USB_DC_SUSPEND) return RP_USB_COMPLETION;
    return RP_NO_HINTS;
}

static int observe(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *k = as_zmk_keycode_state_changed(eh);
    bool allow = k && hint_mode() != RP_NO_HINTS &&
                 rrgb_overlay_key_reactive(0, rrgb_now());
    uint8_t mods = allow ? zmk_hid_get_explicit_mods() | k->implicit_modifiers |
                           k->explicit_modifiers : 0;
    bool signal;
    k_spinlock_key_t key = k_spin_lock(&lock);
    if (!allow) {
        signal = rp_stop(&session);
    } else {
        uint32_t hid = k->usage_page == HID_USAGE_KEY ? k->keycode : 0;
        signal = rp_input(&session, hid, mods, k->state, k_uptime_get_32());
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

static bool can_offer(void) {
    return hint_mode() == RP_USB_COMPLETION && rrgb_param_get(RRGB_P_VAL) &&
           !(zmk_hid_indicators_get_current_profile() & BIT(HID_USAGE_LED_CAPS_LOCK - 1)) &&
           rrgb_overlay_key_reactive(0, rrgb_now());
}

unsigned rp_accept(char *out) {
    if (!can_offer()) return 0;
    k_spinlock_key_t key = k_spin_lock(&lock);
    unsigned n = rp_take_offer(&session, out, k_uptime_get_32());
    k_spin_unlock(&lock, key);
    if (n) k_sem_give(&wake);
    return n;
}

/* The model worker owns this snapshot. Key events can invalidate its ticket
 * between dictionary blocks and between speculative model steps. */
static struct rp_job running;

static bool cancelled(void) {
    k_spinlock_key_t key = k_spin_lock(&lock);
    bool stale = !rp_eligible(&session, running, k_uptime_get_32());
    k_spin_unlock(&lock, key);
    return stale || !can_offer();
}

static void consider(struct rp_job job) {
    if (job.key == ' ' || !can_offer()) return;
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
    unsigned n = rp_complete(prefix, length, rp_scores(), suffix, cancelled);
    if (n && !cancelled()) {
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
    k_spin_unlock(&lock, key);
    if (!active || hint_mode() == RP_NO_HINTS) return;
    bool show_tab = can_offer();
    key = k_spin_lock(&lock);
    struct rp_frame frame = rp_render_frame(&session, k_uptime_get_32(), show_tab);
    k_spin_unlock(&lock, key);
    rp_paint(px, n, brightness, frame);
}
