#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zmk/ble.h>
#include <zmk/hid.h>
#include "complete.h"
#include "tab.h"

/* Both pinned ZMK ports export these objects in app/src/hog.c. The standard
 * report queue resolves the active connection at dequeue time. A completion
 * needs one connection for the entire suffix, including the final key-up. */
extern const struct bt_gatt_service_static hog_svc;
extern struct k_work_q hog_work_q;
extern struct k_work hog_keyboard_work;

/* Find the keyboard input characteristic by its HID Report Reference
 * descriptor. Consumer, mouse and LED reports share the same value UUID. */
static const struct bt_gatt_attr *keyboard_input(void) {
    enum { HID_INPUT = 1 };
    const struct bt_gatt_attr *value = NULL;
    for (size_t i = 0; i < hog_svc.attr_count; ++i) {
        const struct bt_gatt_attr *attr = &hog_svc.attrs[i];
        if (!bt_uuid_cmp(attr->uuid, BT_UUID_HIDS_REPORT)) {
            value = attr;
        } else if (value && !bt_uuid_cmp(attr->uuid, BT_UUID_HIDS_REPORT_REF)) {
            const uint8_t *ref = attr->user_data;
            if (ref && ref[0] == ZMK_HID_REPORT_ID_KEYBOARD && ref[1] == HID_INPUT) return value;
            value = NULL;
        }
    }
    return NULL;
}

static bool subscribed(struct bt_conn *conn, const struct bt_gatt_attr *attr) {
    return conn && attr && bt_conn_get_security(conn) >= BT_SECURITY_L2 &&
           bt_gatt_is_subscribed(conn, attr, BT_GATT_CCC_NOTIFY);
}

bool rp_ble_ready(void) {
    struct bt_conn *conn = zmk_ble_active_profile_conn();
    if (!conn) return false;
    bool ready = subscribed(conn, keyboard_input());
    bt_conn_unref(conn);
    return ready;
}

static atomic_t busy;
static struct {
    struct bt_conn *conn;
    const struct bt_gatt_attr *attr;
    uint32_t token;
    uint8_t keys[RP_SUFFIX_MAX];
    unsigned count;
} pending;

static void finish(void) {
    if (pending.conn) bt_conn_unref(pending.conn);
    memset(&pending, 0, sizeof pending);
    atomic_clear(&busy);
}

static bool same_connection(void) {
    struct bt_conn *current = zmk_ble_active_profile_conn();
    if (!current) return false;
    bool same = current == pending.conn && subscribed(current, pending.attr);
    bt_conn_unref(current);
    return same;
}

/* HOG's own work queue serializes this with ordinary keyboard reports. The
 * system work queue that handles Tab cannot wait for BLE transmit buffers. */
static void send_suffix(struct k_work *work) {
    (void)work;
    const struct zmk_hid_keyboard_report_body up = {0};
    for (unsigned i = 0; i < pending.count; ++i) {
        if (!rp_delivery_valid(pending.token) || !same_connection()) break;
        struct zmk_hid_keyboard_report_body down = {0};
        uint8_t key = pending.keys[i];
#if defined(CONFIG_ZMK_HID_REPORT_TYPE_NKRO)
        if (key >= sizeof down.keys * 8) break;
        down.keys[key / 8] = 1u << (key % 8);
#else
        down.keys[0] = key;
#endif
        if (bt_gatt_notify(pending.conn, pending.attr, &down, sizeof down)) break;
        /* Even a switch during key-down must leave the original host idle.
         * Never retry a press or redirect a release to a different peer. */
        if (bt_gatt_notify(pending.conn, pending.attr, &up, sizeof up)) {
            bt_gatt_notify(pending.conn, pending.attr, &up, sizeof up);
            break;
        }
    }
    finish();
}

static K_WORK_DEFINE(suffix_work, send_suffix);

bool rp_ble_start(const uint8_t *keys, unsigned n, uint32_t token) {
    if (!keys || !n || n > RP_SUFFIX_MAX || k_work_busy_get(&hog_keyboard_work) ||
        !atomic_cas(&busy, 0, 1)) return false;
    pending.conn = zmk_ble_active_profile_conn();
    pending.attr = keyboard_input();
    if (!subscribed(pending.conn, pending.attr) || !rp_delivery_valid(token)) {
        finish();
        return false;
    }
    pending.token = token;
    pending.count = n;
    memcpy(pending.keys, keys, n);
    if (k_work_submit_to_queue(&hog_work_q, &suffix_work) <= 0) {
        finish();
        return false;
    }
    return true;
}
