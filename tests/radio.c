/* Real Evision TX ring and ACK parser with a synthetic clock and radio. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "proto.h"

#ifndef RF24G_KBD_STATE_LEN
#define RF24G_KBD_STATE_LEN 8u
#endif

static struct rf24g_state g_state;
static bool g_enabled, usb, held;
static uint32_t now, generation, g_idle_ticks;
typedef int k_spinlock_key_t;
struct k_spinlock { bool held; };
static int k_spin_lock(struct k_spinlock *lock) {
    assert(!lock->held);
    lock->held = true;
    return 0;
}
static void k_spin_unlock(struct k_spinlock *lock, int key) {
    assert(lock->held && !key);
    lock->held = false;
}

static uint32_t k_uptime_get_32(void) { return now; }
struct k_work { int unused; };
static struct k_work rf24g_rx_work;
static int k_sys_work_q;
static bool system_queue, drop_ack;
static int k_work_queue_thread_get(int *q) { assert(q == &k_sys_work_q); return 1; }
static int k_current_get(void) { return system_queue; }
static void k_msleep(unsigned ms);
static bool rp_usb_injecting(void) { return usb; }
static void kick_tx_if_idle(bool poll) {
    if (g_enabled && !g_state.tx_in_flight) rf24g_prepare_tx(&g_state, poll);
}

#include "radio.inc"

bool rp_delivery_valid(uint32_t token) {
    return !held && token == generation && rp_rf_ready();
}

static void ack(uint8_t leds) {
    assert(g_state.has_pending_frame && g_state.tx_in_flight);
    uint8_t rx[32] = {0};
    rx[6] = g_state.seq;
    rx[7] = RF24G_ACK_SHORT_MAGIC;
    rx[8] = leds;
    uint16_t crc = rf24g_crc16(rx + 6, 3);
    rx[9] = (uint8_t)crc;
    rx[10] = (uint8_t)(crc >> 8);
    struct rf24g_rx_result result = {0};
    rf24g_on_rx(&g_state, rx, sizeof rx, &result);
    assert(result.acked && result.kind == RF24G_RX_SHORT_ACK);
    rp_rf_ack(&g_state.pending_entry, true);
    kick_tx_if_idle(false);
}

static void rf24g_rx_work_handler(struct k_work *work) {
    assert(work == &rf24g_rx_work && rp_rf_leaving && !rp_rf_lock.held);
    if (drop_ack) {
        rf24g_on_timeout(&g_state);
        kick_tx_if_idle(false);
    } else {
        ack(0);
    }
}

static void k_msleep(unsigned ms) {
    assert(ms == 1 && !rp_rf_lock.held && !rp_rf_ready());
    now += ms;
    if (!system_queue) rf24g_rx_work_handler(&rf24g_rx_work);
}

static void connect_receiver(void) {
    rf24g_state_init(&g_state, 1, 0x12345678);
    ++generation;
    usb = held = false;
    g_enabled = true;
    rp_rf_reset(true);
    assert(!rp_rf_ready());
    g_state.resync_needed = false;
    kick_tx_if_idle(true);
    ack(0);
    assert(rp_rf_ready());
}

static void expect_report(uint8_t key) {
    uint8_t data[RF24G_KBD_STATE_LEN] = {0};
#if RF24G_KBD_STATE_LEN == 8u
    data[2] = key;
    assert(g_state.tx_buf[10] == RF24G_RPT_KEYBOARD);
#else
    if (key) data[key / 8] = 1u << (key % 8);
    assert(g_state.tx_buf[10] == RF24G_RPT_NKRO);
#endif
    assert(g_state.tx_in_flight && g_state.has_pending_frame);
    assert(g_state.tx_buf[11] == sizeof data && !memcmp(g_state.tx_buf + 12, data, sizeof data));
    assert(rf24g_queue_count(&g_state) == (key ? 1 : 0));
}

static void expect_stopped(void) {
    rp_rf_tick();
    assert(!rp_rf_word.count && !g_state.tx_in_flight && !g_state.has_pending_frame);
    assert(!rf24g_queue_count(&g_state));
}

static void test_repeats(void) {
    now = UINT32_MAX - 4;
    connect_receiver();
    uint8_t keys[17] = {21, 21, 18, 26, 0x37, 17, 23, 11, 4, 4, 4, 4, 4, 4, 4, 4};
    uint8_t copy[16];
    memcpy(copy, keys, sizeof copy);
    assert(!rp_rf_start(NULL, 4, generation));
    assert(!rp_rf_start(keys, 0, generation));
    assert(!rp_rf_start(keys, 17, generation));
    assert(!rp_rf_start((uint8_t[]){255}, 1, generation));
    assert(!rp_rf_start(keys, 1, generation - 1));
    assert(rp_rf_start(keys, 16, generation));
    assert(!rp_rf_start(keys, 1, generation));
    memset(keys, 0, sizeof keys);
    for (unsigned i = 0; i < sizeof copy; ++i) {
        ++now;
        rp_rf_tick();
        expect_report(copy[i]);
        uint8_t seq = g_state.seq;
        rf24g_on_timeout(&g_state);
        kick_tx_if_idle(false);
        rp_rf_tick();
        assert(g_state.seq == seq);
        expect_report(copy[i]);
        ack(0);
        rp_rf_tick();
        expect_report(0);
        ack(0);
    }
    expect_stopped();
}

static void test_cancel(void) {
    const uint8_t keys[] = {23, 17};
    for (unsigned reason = 0; reason < 8; ++reason) {
        connect_receiver();
        assert(rp_rf_start(keys, 2, generation));
        rp_rf_tick();
        expect_report(23);
        ack(0);
        expect_report(0);
        ack(reason == 0 ? 2 : 0);
        switch (reason) {
        case 1: held = true; break;
        case 2: ++generation; break;
        case 3: usb = true; break;
        case 4: ++g_state.pair_id; break;
        case 5: now += RP_RF_ACK_MS; break;
        case 6: now += RP_RF_WORD_MS; kick_tx_if_idle(true); ack(0); break;
        case 7: g_enabled = false; break;
        }
        expect_stopped();
    }
    connect_receiver();
    assert(rp_rf_start(keys, 2, generation));
    rp_rf_tick();
    expect_report(23);
    rf24g_start_pairing(&g_state, true);
    rp_rf_reset(true);
    assert(!rp_rf_ready() && !rp_rf_start(keys, 2, generation));
    expect_stopped();
}

static void test_congestion(void) {
    connect_receiver();
    const uint8_t keys[] = {4, 5};
    uint8_t payload[2] = {0};
    for (unsigned i = 0; i < RF24G_QUEUE_SIZE; ++i)
        assert(rf24g_enqueue(&g_state, RF24G_RPT_CONSUMER, payload, sizeof payload));
    assert(rp_rf_start(keys, 2, generation));
    rp_rf_tick();
    assert(rf24g_queue_count(&g_state) == RF24G_QUEUE_SIZE && !rp_rf_word.next);
    kick_tx_if_idle(false);
    for (unsigned i = 0; i < RF24G_QUEUE_SIZE; ++i) {
        assert(g_state.pending_entry.report_type == RF24G_RPT_CONSUMER);
        ack(0);
    }
    rp_rf_tick();
    expect_report(4);
    for (unsigned retry = 0; retry < 100 && !g_state.resync_needed; ++retry) {
        rf24g_on_timeout(&g_state);
        kick_tx_if_idle(false);
    }
    assert(g_state.resync_needed);
    g_state.resync_needed = false;
    rp_rf_reset(false);
    assert(!rp_rf_ready());
    expect_report(0);
    ack(0);
    expect_stopped();
}

static void test_leave(void) {
    const uint8_t keys[] = {23, 17};
    for (unsigned i = 0; i < 8; ++i) {
        connect_receiver();
        system_queue = i & 1;
        drop_ack = i & 2;
        assert(rp_rf_start(keys, 2, generation));
        rp_rf_tick();
        expect_report(23);
        if (i & 4) {
            ack(0);
            expect_report(0);
        }
        uint32_t start = now;
        rp_rf_leave();
        assert(!rp_rf_ready() && !rp_rf_word.count);
        assert(now - start == (drop_ack ? RP_RF_DRAIN_MS : i & 4 ? 1 : 2));
        if (!drop_ack) {
            assert(!rp_rf_releasing);
            expect_stopped();
        }
        rp_rf_reset(true);
        assert(!rp_rf_releasing && !rf24g_queue_count(&g_state));
    }
    connect_receiver();
    uint32_t start = now;
    rp_rf_leave();
    assert(now == start && !rp_rf_ready());
}

int main(void) {
    test_repeats();
    test_cancel();
    test_congestion();
    test_leave();
    puts("Evision completion passed: repeated keys, 16-key suffix, ACK pacing and cancellation");
    return 0;
}
