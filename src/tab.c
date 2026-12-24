#define DT_DRV_COMPAT rainy_behavior_predict_tab

#include <zephyr/device.h>
#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/hid.h>
#include <zmk/keymap.h>
#include <zmk/usb.h>
#include <zmk/usb_hid.h>
#include "complete.h"
#include "keys.h"
#include "tab.h"

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

/* Only the physical ANSI Tab on the pinned base layout may accept a word. */
enum { TAB_POSITION = 30 };
static bool consumed;

static bool ready(void) {
    const struct zmk_hid_keyboard_report_body *body = &zmk_hid_get_keyboard_report()->body;
    if (zmk_keymap_highest_layer_active() != 0 || zmk_hid_get_explicit_mods() ||
        body->modifiers || zmk_endpoint_get_selected().transport != ZMK_TRANSPORT_USB ||
        !zmk_usb_is_hid_ready() || zmk_usb_get_status() == USB_DC_SUSPEND ||
        zmk_ble_passkey_entry_active()) {
        return false;
    }
    /* A held key could be one of the letters we would subsequently release.
     * Both NKRO bitmaps and HKRO lists are zero when the keyboard is idle. */
    for (size_t i = 0; i < sizeof(body->keys); ++i) {
        if (body->keys[i]) {
            return false;
        }
    }
    return true;
}

static bool complete(void) {
    char suffix[RP_SUFFIX_MAX + 1];
    unsigned n = rp_accept(suffix);
    if (!n || n > RP_SUFFIX_MAX) {
        return false;
    }
    for (unsigned i = 0; i < n; ++i) {
        if (suffix[i] == ' ' || !rp_key_hid(suffix[i])) {
            return false;
        }
    }

    /* Stay on the keymap thread. ZMK's USB driver paces interrupt transfers.
     * Direct HID reports never feed synthetic letters back to the predictor,
     * and cannot be rerouted to Bluetooth if the selected endpoint changes. */
    for (unsigned i = 0; i < n && ready(); ++i) {
        zmk_key_t key = rp_key_hid(suffix[i]);
        zmk_hid_keyboard_press(key);
        int down = zmk_usb_hid_send_keyboard_report();
        zmk_hid_keyboard_release(key);
        int up = zmk_usb_hid_send_keyboard_report();
        if (up && ready()) {
            /* A missed release must not leave the host repeating the letter. */
            up = zmk_usb_hid_send_keyboard_report();
        }
        if (down || up) {
            break;
        }
    }
    /* Never move focus after a partial completion or transport failure. */
    return true;
}

static int pressed(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    if (event.position == TAB_POSITION && ready() && complete()) {
        consumed = true;
        return ZMK_BEHAVIOR_OPAQUE;
    }
    return raise_zmk_keycode_state_changed_from_encoded(HID_USAGE_KEY_KEYBOARD_TAB, true,
                                                       event.timestamp);
}

static int released(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    if (event.position == TAB_POSITION && consumed) {
        consumed = false;
        return ZMK_BEHAVIOR_OPAQUE;
    }
    return raise_zmk_keycode_state_changed_from_encoded(HID_USAGE_KEY_KEYBOARD_TAB, false,
                                                       event.timestamp);
}

static const struct behavior_driver_api tab_api = {
    .binding_pressed = pressed,
    .binding_released = released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &tab_api);
#endif
