/* Compile the production behavior with an instrumented USB endpoint. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "complete.h"
#include "tab.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "tab.c:%d: %s\n", __LINE__, #expr); exit(1); \
} } while (0)
#define DT_HAS_COMPAT_STATUS_OKAY(x) 1
#define IS_ENABLED(x) 0
#define BEHAVIOR_DT_INST_DEFINE(...)
#define ZMK_TRANSPORT_USB 1
#define ZMK_TRANSPORT_BLE 2
#define USB_DC_SUSPEND 3
#define ZMK_BEHAVIOR_OPAQUE 0
#define HID_USAGE_KEY_KEYBOARD_A 4
#define HID_USAGE_KEY_KEYBOARD_TAB 43

struct zmk_behavior_binding;
struct zmk_behavior_binding_event { unsigned position; int timestamp; };
typedef int (*action)(struct zmk_behavior_binding *, struct zmk_behavior_binding_event);
struct behavior_driver_api { action binding_pressed, binding_released; };
struct zmk_hid_keyboard_report_body { unsigned modifiers; unsigned char keys[8]; };
typedef unsigned char zmk_key_t;
static struct { struct zmk_hid_keyboard_report_body body; } report;
static struct { int transport; } endpoint = {ZMK_TRANSPORT_USB};
static int layer, mods, nohid, status, pairing;
#define zmk_hid_get_keyboard_report() (&report)
#define zmk_endpoint_get_selected() endpoint
#define zmk_keymap_highest_layer_active() layer
#define zmk_hid_get_explicit_mods() mods
#define zmk_usb_is_hid_ready() (!nohid)
#define zmk_usb_get_status() status
#define zmk_ble_passkey_entry_active() pairing

static const char *offer;
static unsigned attempts, count, fail, repeat, switch_at, events;
static unsigned char reports[2 * RP_SUFFIX_MAX + 2];
#ifdef CONFIG_RAINY75_RF_24G
typedef int atomic_t;
#define atomic_get(x) (*(x))
#define atomic_set(x, v) (*(x) = (v))
static bool radio;
static unsigned radio_at;
bool rf24g_is_enabled(void) { return radio; }
bool rp_usb_injecting(void);
#endif

unsigned rp_accept(char *out) {
    ++attempts;
    size_t n = strlen(offer);
    if (n <= RP_SUFFIX_MAX) {
        memcpy(out, offer, n);
    }
    offer = "";
    return n;
}

static int zmk_hid_keyboard_press(zmk_key_t key) {
#ifdef CONFIG_RAINY75_RF_24G
    CHECK(rp_usb_injecting() && !radio);
#endif
    CHECK(!report.body.keys[0]);
    report.body.keys[0] = key;
    return 0;
}

static int zmk_hid_keyboard_release(zmk_key_t key) {
    CHECK(report.body.keys[0] == key);
    report.body.keys[0] = 0;
    return 0;
}

static int zmk_usb_hid_send_keyboard_report(void) {
    CHECK(count < sizeof(reports));
    /* A USB release may finish after a switch, but no new letter may start. */
    CHECK(endpoint.transport == ZMK_TRANSPORT_USB || !report.body.keys[0]);
    reports[count++] = report.body.keys[0];
#ifdef CONFIG_RAINY75_RF_24G
    CHECK(rp_usb_injecting());
    if (count == radio_at) radio = true;
#endif
    if (count == switch_at) {
        endpoint.transport = ZMK_TRANSPORT_BLE;
    }
    return count == fail || count == repeat ? -5 : 0;
}

static int raise_zmk_keycode_state_changed_from_encoded(int key, bool down, int ts) {
    CHECK(key == 43 && ts == (down ? 45 : 72));
    CHECK(events == (down ? 0u : 1u));
    ++events;
    return 0;
}

#include "../src/tab.c"

static void press(unsigned position, const char *suggestion) {
    events = attempts = count = 0;
    offer = suggestion;
    struct zmk_behavior_binding_event event = {position, 45};
    CHECK(tab_api.binding_pressed(NULL, event) == ZMK_BEHAVIOR_OPAQUE);
#ifdef CONFIG_RAINY75_RF_24G
    CHECK(!rp_usb_injecting());
#endif
}

static void release(unsigned position) {
    struct zmk_behavior_binding_event event = {position, 72};
    CHECK(tab_api.binding_released(NULL, event) == ZMK_BEHAVIOR_OPAQUE);
    CHECK(!report.body.keys[0]);
}

static void fallback(unsigned position, const char *suggestion, unsigned expected_attempts) {
    press(position, suggestion);
    CHECK(events == 1 && count == 0 && attempts == expected_attempts);
    offer = "late"; /* A suggestion appearing mid-hold must not eat the release. */
    release(position);
    CHECK(events == 2 && count == 0 && attempts == expected_attempts);
}

static void accept_word(const char *suggestion, unsigned expected_reports) {
    press(30, suggestion);
    CHECK(!events && attempts == 1 && count == expected_reports);
    release(30);
    CHECK(!events && attempts == 1 && count == expected_reports);
}

static void test_ble_tab(void) {
    /* Keep USB ready to exercise BLE selection with the cable still attached. */
    endpoint.transport = ZMK_TRANSPORT_BLE;
    fallback(30, "rrow", 0);
    press(30, ".nth");
    CHECK(events == 1 && count == 0 && attempts == 0);
    endpoint.transport = ZMK_TRANSPORT_USB;
    release(30);
    CHECK(events == 2 && count == 0 && attempts == 0);

    /* Switch after either half of the first USB key pair. Drop the tail. */
    for (unsigned i = 1; i <= 2; ++i) {
        switch_at = i;
        accept_word("ab", 2);
        CHECK(endpoint.transport == ZMK_TRANSPORT_BLE);
        CHECK(reports[0] == 4 && !reports[1]);
        switch_at = 0;
        fallback(30, "b", 0);
        endpoint.transport = ZMK_TRANSPORT_USB;
    }
    switch_at = 1;
    fail = 2;
    accept_word("ab", 3);
    CHECK(endpoint.transport == ZMK_TRANSPORT_BLE && reports[0] == 4 && !reports[1] && !reports[2]);
    switch_at = fail = 0;
    endpoint.transport = ZMK_TRANSPORT_USB;
    accept_word("tn", 4);
    CHECK(!memcmp(reports, (unsigned char[]){23, 0, 17, 0}, 4));
}

#ifdef CONFIG_RAINY75_RF_24G
static void test_rf_tab(void) {
    /* The driver can own the report while ZMK still selects USB. */
    radio = true;
    fallback(30, "rrow", 0);
    press(30, ".nth");
    CHECK(events == 1 && count == 0 && attempts == 0);
    radio = false;
    release(30);
    CHECK(events == 2 && count == 0 && attempts == 0);

    for (unsigned i = 1; i <= 2; ++i) {
        radio_at = i;
        accept_word("ab", 2);
        CHECK(radio && reports[0] == 4 && !reports[1]);
        radio_at = 0;
        fallback(30, "b", 0);
        radio = false;
    }
    radio_at = 1;
    fail = 2;
    accept_word("ab", 3);
    CHECK(radio && reports[0] == 4 && !reports[1] && !reports[2]);
    radio_at = fail = 0;
    radio = false;
    accept_word("tn", 4);
}
#endif

int main(void) {
    fallback(30, "", 1);
    fallback(31, "word", 0);
    for (unsigned bit = 0; bit < 8; ++bit) {
        mods = 1u << bit;
        fallback(30, "word", 0);
    }
    mods = 0;
    report.body.modifiers = 1; fallback(30, "word", 0); report.body.modifiers = 0;
    report.body.keys[7] = 14; fallback(30, "word", 0); report.body.keys[7] = 0;
    layer = 1; fallback(30, "word", 0); layer = 0;
    nohid = 1; fallback(30, "word", 0); nohid = 0;
    status = USB_DC_SUSPEND; fallback(30, "word", 0); status = 0;
    endpoint.transport = 0; fallback(30, "word", 0); endpoint.transport = ZMK_TRANSPORT_USB;
    pairing = 1; fallback(30, "word", 0); pairing = 0;

    fallback(30, "x\n", 1);
    fallback(30, ",\t", 1);
    fallback(30, "x ", 1);
    fallback(30, "x/", 1);
    fallback(30, "xA", 1);
    fallback(30, "abcdefghijklmnopq", 1);
    accept_word("ook", 6);
    CHECK(!memcmp(reports, (unsigned char[]){18, 0, 18, 0, 14, 0}, 6));
    fallback(30, "", 1); /* Next Tab must still work. */
    accept_word("abcdefghijklmnop", 32);
    accept_word(".nth", 8);
    CHECK(!memcmp(reports, (unsigned char[]){0x37, 0, 17, 0, 23, 0, 11, 0}, 8));
    accept_word("`[];',.", 14);
    CHECK(!memcmp(reports, (unsigned char[]){0x35, 0, 0x2f, 0, 0x30, 0, 0x33, 0,
                                             0x34, 0, 0x36, 0, 0x37, 0}, 14));

    fail = 1; accept_word("abc", 2);
    CHECK(reports[0] == 4 && !reports[1]);
    fail = 2; accept_word("ab", 5);
    CHECK(!memcmp(reports, (unsigned char[]){4, 0, 0, 5, 0}, 5));
    repeat = 3; accept_word("ab", 3);
    CHECK(!reports[1] && !reports[2]);
    fail = repeat = 0;
    test_ble_tab();
#ifdef CONFIG_RAINY75_RF_24G
    test_rf_tab();
#endif
    puts("Tab behavior passed (mock HID)");
    return 0;
}
