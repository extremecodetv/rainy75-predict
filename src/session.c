#include "session.h"
#include "keys.h"
#include <string.h>

static void clear_frame(struct rp_session *s) {
    s->frame = (struct rp_frame){0};
    s->offered = 0;
    s->shown = false;
    memset(s->suffix, 0, sizeof s->suffix);
}

static void discard(struct rp_session *s) {
    s->generation++;
    s->has_context = false;
    clear_frame(s);
    memset(s->prefix, 0, sizeof s->prefix);
    s->length = 0;
    memset(s->pending, 0, sizeof s->pending);
    s->count = s->head = 0;
}

/* The adapter gates input by effect and output. Only wake the worker if
 * there is queued input or model context to invalidate. */
bool rp_stop(struct rp_session *s) {
    bool signal = s->has_context;
    if (signal) discard(s);
    s->shifts = 0;
    return signal;
}

bool rp_input(struct rp_session *s, uint32_t hid, uint8_t mods, bool down, uint32_t now) {
    /* Observe both Shift keys independently of HID listener ordering. */
    uint8_t bit = hid == 0xe1 ? 1 : (hid == 0xe5 ? 2 : 0);
    if (bit) {
        uint8_t before = s->shifts;
        s->shifts = down ? before | bit : before & ~bit;
        if (down && before != s->shifts) {
            clear_frame(s);
            s->ticket++;
        }
        return false;
    }
    if (!down) return false;
    char letter = rp_key_from_hid(hid);
    /* A shifted punctuation key can be a US shortcut or delimiter. */
    if ((mods & ~0x22) || !letter ||
        ((s->shifts || (mods & 0x22)) && letter != ' ' && (letter < 'a' || letter > 'z'))) {
        discard(s);
        return true;
    }
    if (s->count == RP_QUEUE) {
        discard(s); /* Never let the model continue across a gap in input. */
    }
    s->has_context = true;
    s->last = now;
    s->ticket++;
    clear_frame(s);
    if (letter == ' ') {
        memset(s->prefix, 0, sizeof s->prefix);
        s->length = 0;
    } else if (s->length < RP_PREFIX_MAX) {
        s->prefix[s->length++] = letter;
    } else {
        s->length = RP_PREFIX_MAX + 1; /* Skip an overlong word until a boundary. */
    }
    s->pending[(s->head + s->count) % RP_QUEUE] = letter;
    s->count++;
    return true;
}

struct rp_job rp_take(struct rp_session *s) {
    struct rp_job job = {.generation = s->generation, .ticket = s->ticket};
    if (s->count) {
        job.key = s->pending[s->head];
        s->pending[s->head] = 0;
        s->head = (s->head + 1) % RP_QUEUE;
        --s->count;
        job.ticket -= s->count;
    }
    return job;
}

void rp_publish(struct rp_session *s, struct rp_job job, struct rp_hint hint, uint32_t now) {
    if (job.key && job.generation == s->generation &&
        job.ticket == s->ticket && now - s->last < RP_HINT_MS) {
        s->frame = (struct rp_frame){.mode = RP_PREDICTION, .hint = hint};
    }
}

bool rp_eligible(const struct rp_session *s, struct rp_job job, uint32_t now) {
    return !s->shifts && job.key && !s->count &&
           s->length >= 3 && s->length <= RP_PREFIX_MAX &&
           job.generation == s->generation && job.ticket == s->ticket &&
           now - s->last < RP_HINT_MS;
}

bool rp_offer(struct rp_session *s, struct rp_job job, const char *suffix, unsigned n, uint32_t now) {
    if (!rp_eligible(s, job, now) || now - s->last < RP_PAUSE_MS ||
        s->frame.mode != RP_PREDICTION || !n || n > RP_SUFFIX_MAX || !suffix) {
        return false;
    }
    for (unsigned i = 0; i < n; ++i) {
        if (suffix[i] == ' ' || !rp_key_hid(suffix[i])) return false;
    }
    memcpy(s->suffix, suffix, n);
    s->suffix[n] = '\0';
    s->offered = n;
    s->shown = false;
    s->frame.tab = true;
    return true;
}

unsigned rp_take_offer(struct rp_session *s, char *out, uint32_t now) {
    if (s->shifts || !s->shown || !s->offered || !out ||
        now - s->last_frame >= RP_FRAME_MS || !rp_frame_get(s, now).tab) return 0;
    unsigned n = s->offered;
    memcpy(out, s->suffix, n + 1);
    discard(s);
    return n;
}

struct rp_frame rp_frame_get(const struct rp_session *s, uint32_t now) {
    uint32_t ttl = s->frame.tab ? RP_TAB_MS : RP_HINT_MS;
    return now - s->last < ttl ? s->frame : (struct rp_frame){0};
}

/* A computed suffix alone must never change Tab. Stop accepting it if the
 * renderer leaves the profile or stops presenting fresh frames. */
struct rp_frame rp_render_frame(struct rp_session *s, uint32_t now, bool allow_tab) {
    struct rp_frame frame = rp_frame_get(s, now);
    if (frame.mode == RP_DARK) {
        clear_frame(s);
        return frame;
    }
    frame.tab = frame.tab && allow_tab;
    s->shown = frame.tab;
    s->last_frame = now;
    return frame;
}
