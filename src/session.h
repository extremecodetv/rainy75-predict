#pragma once
#include "lighting.h"
#include "complete.h"

enum { RP_IDLE_MS = 30000, RP_HINT_MS = 1500, RP_QUEUE = 16 };
enum { RP_PAUSE_MS = 350, RP_TAB_MS = 3000, RP_FRAME_MS = 100, RP_PREFIX_MAX = 16 };

/* All session operations run under the adapter's short lock. Time is uptime in ms. */
struct rp_session {
    uint32_t generation, ticket, last, last_frame;
    char pending[RP_QUEUE];
    char prefix[RP_PREFIX_MAX + 1], suffix[RP_SUFFIX_MAX + 1];
    uint8_t length, offered;
    bool shown;
    uint8_t head, count, shifts;
    bool enabled;
    struct rp_frame frame;
};
struct rp_job {
    uint32_t generation, ticket;
    char key;
};

void rp_stop(struct rp_session *s);
bool rp_idle(struct rp_session *s, uint32_t now);
bool rp_input(struct rp_session *s, uint32_t hid, uint8_t mods, bool down, uint32_t now);
struct rp_job rp_take(struct rp_session *s);
bool rp_eligible(const struct rp_session *s, struct rp_job job, uint32_t now);
bool rp_offer(struct rp_session *s, struct rp_job job, const char *suffix, unsigned n, uint32_t now);
unsigned rp_take_offer(struct rp_session *s, char *out, uint32_t now);
void rp_publish(struct rp_session *s, struct rp_job job, struct rp_hint hint, uint32_t now);
struct rp_frame rp_frame_get(const struct rp_session *s, uint32_t now);
struct rp_frame rp_render_frame(struct rp_session *s, uint32_t now, bool allow_tab);
