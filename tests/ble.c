/* Defer the real BLE worker until the test changes connection or profile. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "complete.h"
#include "tab.h"

typedef int atomic_t;
static bool atomic_cas(atomic_t *v, int from, int to) {
    if (*v != from) return false;
    *v = to;
    return true;
}
#define atomic_clear(v) (*(v) = 0)
struct k_work { void (*handler)(struct k_work *); };
struct k_work_q { int unused; };
struct k_work_q hog_work_q;
struct k_work hog_keyboard_work;
#define K_WORK_DEFINE(name, fn) struct k_work name = {fn}
static struct k_work *queued;
static int submit = 1;
static bool draining;
static int k_work_busy_get(struct k_work *work) {
    assert(work == &hog_keyboard_work);
    return draining;
}
static int k_work_submit_to_queue(struct k_work_q *queue, struct k_work *work) {
    assert(queue == &hog_work_q && !queued);
    if (submit > 0) queued = work;
    return submit;
}

enum {
    BT_UUID_HIDS_REPORT = 1, BT_UUID_HIDS_REPORT_REF = 2,
    BT_SECURITY_L2 = 2, BT_GATT_CCC_NOTIFY = 1, ZMK_HID_REPORT_ID_KEYBOARD = 1,
};
struct bt_gatt_attr { int uuid; const uint8_t *user_data; };
struct bt_gatt_service_static { const struct bt_gatt_attr *attrs; size_t attr_count; };
static uint8_t keyboard_ref[] = {1, 1};
static const struct bt_gatt_attr attrs[] = {
    {BT_UUID_HIDS_REPORT, NULL}, {BT_UUID_HIDS_REPORT_REF, (uint8_t[]){2, 1}},
    {BT_UUID_HIDS_REPORT, NULL}, {BT_UUID_HIDS_REPORT_REF, (uint8_t[]){1, 2}},
    {BT_UUID_HIDS_REPORT, NULL}, {3, NULL}, {BT_UUID_HIDS_REPORT_REF, keyboard_ref},
};
const struct bt_gatt_service_static hog_svc = {attrs, sizeof attrs / sizeof *attrs};
#define bt_uuid_cmp(a, b) ((a) != (b))
struct bt_conn { int refs, security; bool listening; };
static struct bt_conn first = {0, 2, true}, second = {0, 2, true};
static struct bt_conn *selected = &first;
static struct bt_conn *zmk_ble_active_profile_conn(void) {
    if (selected) ++selected->refs;
    return selected;
}
static void bt_conn_unref(struct bt_conn *c) {
    assert(c && c->refs > 0);
    --c->refs;
}
static int bt_conn_get_security(struct bt_conn *c) { return c->security; }
static bool bt_gatt_is_subscribed(struct bt_conn *c, const struct bt_gatt_attr *attr, int type) {
    assert(c && c->refs && attr == &attrs[4] && type == BT_GATT_CCC_NOTIFY);
    return c->listening;
}

static uint32_t epoch = 5;
bool rp_delivery_valid(uint32_t token) { return token == epoch; }
struct zmk_hid_keyboard_report_body { uint8_t modifiers, reserved, keys[6]; };
static uint8_t reports[2 * RP_SUFFIX_MAX + 1];
static unsigned count, switch_at, cancel_at, fail_at;
static int bt_gatt_notify(struct bt_conn *c, const struct bt_gatt_attr *attr,
                          const void *body, uint16_t len) {
    const struct zmk_hid_keyboard_report_body *r = body;
    assert(c == &first && c->refs && attr == &attrs[4] && len == sizeof *r);
    assert(!r->modifiers && !r->reserved && count < sizeof reports);
    for (unsigned i = 1; i < sizeof r->keys; ++i) assert(!r->keys[i]);
    reports[count++] = r->keys[0];
    if (count == switch_at) selected = &second;
    if (count == cancel_at) ++epoch;
    return count == fail_at ? -1 : 0;
}

#include "../src/ble.c"

static void run(unsigned expected) {
    assert(queued && first.refs == 1 && !count);
    queued->handler(queued);
    assert(count == expected && !first.refs && !second.refs);
    queued = NULL;
    selected = &first;
    count = switch_at = cancel_at = fail_at = 0;
}

int main(void) {
    uint8_t keys[RP_SUFFIX_MAX];
    memset(keys, 21, sizeof keys);
    assert(rp_ble_ready() && !first.refs);
    assert(!rp_ble_start(NULL, 1, epoch) && !rp_ble_start(keys, 0, epoch));
    assert(!rp_ble_start(keys, sizeof keys + 1, epoch));
    assert(!rp_ble_start(keys, 1, epoch - 1));
    selected = NULL;
    assert(!rp_ble_ready() && !rp_ble_start(keys, 1, epoch));
    selected = &first;
    first.security = 1;
    assert(!rp_ble_ready() && !rp_ble_start(keys, 1, epoch));
    first.security = 2;
    first.listening = false;
    assert(!rp_ble_ready() && !rp_ble_start(keys, 1, epoch));
    first.listening = true;
    keyboard_ref[1] = 2;
    assert(!rp_ble_ready() && !rp_ble_start(keys, 1, epoch));
    keyboard_ref[1] = 1;
    draining = true;
    assert(rp_ble_ready() && !rp_ble_start(keys, 1, epoch));
    draining = false;
    for (submit = -1; submit <= 0; submit++) {
        assert(!rp_ble_start(keys, 1, epoch) && !first.refs && !queued);
    }

    assert(rp_ble_start(keys, sizeof keys, epoch));
    assert(rp_ble_ready() && !rp_ble_start(keys, 1, epoch));
    keys[0] = 55; /* Caller may reuse its stack before the worker runs. */
    run(2 * RP_SUFFIX_MAX);
    for (unsigned i = 0; i < RP_SUFFIX_MAX; ++i) {
        assert(reports[2*i] == 21 && !reports[2*i + 1]);
    }

    assert(rp_ble_start(keys, 2, epoch));
    selected = &second;
    run(0);
    assert(rp_ble_start(keys, 2, epoch));
    selected = NULL;
    run(0);
    assert(rp_ble_start(keys, 2, epoch));
    first.listening = false;
    run(0);
    first.listening = true;
    assert(rp_ble_start(keys, 2, epoch));
    ++epoch;
    run(0);
    for (unsigned i = 1; i <= 2; ++i) {
        switch_at = i;
        assert(rp_ble_start(keys, 2, epoch));
        run(2);
        assert(reports[0] == 55 && !reports[1]);
        cancel_at = i;
        assert(rp_ble_start(keys, 2, epoch));
        run(2);
        assert(reports[0] == 55 && !reports[1]);
    }
    fail_at = 1;
    assert(rp_ble_start(keys, 2, epoch));
    run(1);
    fail_at = 2;
    switch_at = 1;
    assert(rp_ble_start(keys, 2, epoch));
    run(3);
    assert(reports[0] == 55 && !reports[1] && !reports[2]);
    assert(rp_ble_start(keys, 2, epoch));
    run(4);
    assert(reports[0] == 55 && !reports[1] && reports[2] == 21 && !reports[3]);
    puts("BLE completion passed (mock HOG queue, subscription, pinned connection and releases)");
    return 0;
}
