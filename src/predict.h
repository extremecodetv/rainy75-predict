#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { RP_TOP = 3 };
struct rp_hint {
    char letter[RP_TOP]; /* Unshifted US keycaps, most likely first. */
};

/* Single owner. Only the inference thread may call these functions. */
bool rp_init(void);
void rp_reset(void);
struct rp_hint rp_next(char input);
const float *rp_scores(void);
