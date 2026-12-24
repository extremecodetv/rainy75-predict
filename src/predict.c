#include "predict.h"
#include "keys.h"
#include "model.h"
#include "symbols.h"

extern const uint8_t ms_model_data[];
extern void rp_clear_cache(void);

_Static_assert(MS_SYMBOLS == KB_SYMBOLS && KB_FIRST_LETTER + 26 == MS_SYMBOLS,
               "Incompatible symbol table");

static float scores[MS_SYMBOLS];

const float *rp_scores(void) {
    return scores;
}

void rp_reset(void) {
    rp_clear_cache();
    for (unsigned i = 0; i < MS_SYMBOLS; ++i) {
        scores[i] = 0;
    }
}

bool rp_init(void) {
    if (!ms_open(ms_model_data)) {
        return false;
    }
    rp_reset();
    return true;
}

struct rp_hint rp_next(char input) {
    uint8_t symbol = rp_symbol(input);
    if (!symbol) {
        rp_reset();
        return (struct rp_hint){0};
    }
    if (ms_length() >= MS_CONTEXT) {
        rp_reset();
    }
    if (!ms_length()) {
        ms_step(KB_BOS, scores);
    }
    ms_step(symbol, scores);

    /* Rank letters by log probability. No softmax or exponentials in the renderer. */
    uint8_t top[RP_TOP] = {0};
    for (unsigned i = 0; i < MS_SYMBOLS; ++i) {
        char key = rp_key_from_symbol(i);
        if (!key || key == ' ') continue;
        for (int j = 0; j < RP_TOP; ++j) {
            if (!top[j] || scores[i] > scores[top[j]]) {
                for (int k = RP_TOP - 1; k > j; --k) {
                    top[k] = top[k-1];
                }
                top[j] = i;
                break;
            }
        }
    }
    struct rp_hint hint = {0};
    for (int j = 0; j < RP_TOP; ++j) hint.letter[j] = rp_key_from_symbol(top[j]);
    return hint;
}
