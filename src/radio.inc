/* Included in the staged Evision driver, beside its private TX queue. */
extern bool rp_delivery_valid(uint32_t token);

enum { RP_RF_ACK_MS = 100, RP_RF_WORD_MS = 250, RP_RF_DRAIN_MS = 6 };
static struct k_spinlock rp_rf_lock;
static uint32_t rp_rf_peer, rp_rf_last_ack;
static bool rp_rf_releasing, rp_rf_leaving;
static struct {
    uint32_t token, started;
    uint8_t keys[16], count, next;
} rp_rf_word;

/* A selected or paired dongle may be unplugged. A short ACK is also the
 * source of the receiver's current Caps Lock state. */
static void rp_rf_ack(const struct rf24g_queue_entry *sent, bool short_ack) {
    k_spinlock_key_t key = k_spin_lock(&rp_rf_lock);
    if (short_ack) {
        rp_rf_peer = g_state.pair_id;
        rp_rf_last_ack = k_uptime_get_32();
    }
    if (rp_rf_releasing && (sent->report_type == RF24G_RPT_KEYBOARD ||
                            sent->report_type == RF24G_RPT_NKRO) &&
        sent->len == RF24G_KBD_STATE_LEN &&
        !memcmp(sent->data, (uint8_t[RF24G_KBD_STATE_LEN]){0}, sent->len))
        rp_rf_releasing = false;
    k_spin_unlock(&rp_rf_lock, key);
}

static bool rp_rf_live(uint32_t now) {
    return g_enabled && !rp_rf_leaving && g_state.mode == RF24G_MODE_NORMAL && !g_state.resync_needed &&
           rp_rf_peer && rp_rf_peer != UINT32_MAX && rp_rf_peer == g_state.pair_id &&
           now - rp_rf_last_ack < RP_RF_ACK_MS && !(g_state.hid_leds & 2u);
}

bool rp_rf_ready(void) {
    k_spinlock_key_t key = k_spin_lock(&rp_rf_lock);
    bool ready = rp_rf_live(k_uptime_get_32());
    k_spin_unlock(&rp_rf_lock, key);
    return ready;
}

/* A retry drop already forces a fresh physical report. On a change of
 * receiver, also discard any reports left over from the previous peer. */
static void rp_rf_reset(bool handover) {
    k_spinlock_key_t key = k_spin_lock(&rp_rf_lock);
    rp_rf_peer = 0;
    memset(&rp_rf_word, 0, sizeof rp_rf_word);
    if (handover) {
        rp_rf_releasing = rp_rf_leaving = false;
        g_state.q_tail = g_state.q_head;
        g_state.has_pending_frame = false;
        g_state.resync_needed = g_enabled && g_state.mode == RF24G_MODE_NORMAL;
    }
    k_spin_unlock(&rp_rf_lock, key);
}

static void rf24g_rx_work_handler(struct k_work *work);

/* Fn and the radio can share the system work queue. While switching away,
 * let the driver's normal ACK/timeout handler finish the current key-up.
 * A missing receiver must never prevent an output switch. */
static void rp_rf_leave(void) {
    k_spinlock_key_t key = k_spin_lock(&rp_rf_lock);
    rp_rf_leaving = true;
    memset(&rp_rf_word, 0, sizeof rp_rf_word);
    for (unsigned i = 0; i < RP_RF_DRAIN_MS && rp_rf_releasing; ++i) {
        k_spin_unlock(&rp_rf_lock, key);
        k_msleep(1);
        if (k_current_get() == k_work_queue_thread_get(&k_sys_work_q))
            rf24g_rx_work_handler(&rf24g_rx_work);
        key = k_spin_lock(&rp_rf_lock);
    }
    k_spin_unlock(&rp_rf_lock, key);
}

bool rp_rf_start(const uint8_t *keys, unsigned n, uint32_t token) {
    if (!keys || !n || n > sizeof rp_rf_word.keys || !rp_delivery_valid(token)) return false;
    for (unsigned i = 0; i < n; ++i) {
        /* Bound the NKRO index even if a future caller passes an invalid usage. */
        if (keys[i] < 4 || keys[i] >= 15 * 8) return false;
    }
    k_spinlock_key_t key = k_spin_lock(&rp_rf_lock);
    uint32_t now = k_uptime_get_32();
    bool start = !rp_rf_word.count && rp_rf_live(now);
    if (start) {
        memcpy(rp_rf_word.keys, keys, n);
        rp_rf_word.token = token;
        rp_rf_word.started = now;
        rp_rf_word.count = n;
    }
    k_spin_unlock(&rp_rf_lock, key);
    return start;
}

/* Run after the physical HID sync, on the same work queue as RX and retries.
 * Queue only one press/release pair at a time. Even 16 identical letters
 * fit a 16-report ring and every release precedes the next press. */
static void rp_rf_tick(void) {
    k_spinlock_key_t key = k_spin_lock(&rp_rf_lock);
    uint32_t token = rp_rf_word.token;
    bool busy = rp_rf_word.count != 0;
    k_spin_unlock(&rp_rf_lock, key);
    if (!busy) return;

    /* The adapter can call rp_rf_ready() when validating the route. */
    bool valid = !rp_usb_injecting() && rp_delivery_valid(token);
    key = k_spin_lock(&rp_rf_lock);
    uint32_t now = k_uptime_get_32();
    if (!rp_rf_word.count || token != rp_rf_word.token) {
        k_spin_unlock(&rp_rf_lock, key);
        return;
    }
    bool send = false;
    if (!valid || !rp_rf_live(now) || now - rp_rf_word.started >= RP_RF_WORD_MS) {
        memset(&rp_rf_word, 0, sizeof rp_rf_word);
    } else if (!g_state.tx_in_flight && !g_state.has_pending_frame &&
               rf24g_queue_count(&g_state) == 0) {
        uint8_t hid = rp_rf_word.keys[rp_rf_word.next];
        uint8_t down[RF24G_KBD_STATE_LEN] = {0}, up[RF24G_KBD_STATE_LEN] = {0};
#if RF24G_KBD_STATE_LEN == 8u
        uint8_t type = RF24G_RPT_KEYBOARD;
        down[2] = hid;
#else
        uint8_t type = RF24G_RPT_NKRO;
        down[hid / 8] = 1u << (hid % 8);
#endif
        /* Reserve both halves before kicking TX. Never change ZMK's shared
         * HID report, which may simultaneously be visible over USB. */
        send = rf24g_enqueue(&g_state, type, down, sizeof down) &&
               rf24g_enqueue(&g_state, type, up, sizeof up);
        if (send) rp_rf_releasing = true;
        else g_state.q_head = g_state.q_tail;
        if (!send || ++rp_rf_word.next == rp_rf_word.count)
            memset(&rp_rf_word, 0, sizeof rp_rf_word);
    }
    k_spin_unlock(&rp_rf_lock, key);
    if (send) {
        g_idle_ticks = 0;
        kick_tx_if_idle(false);
    }
}
