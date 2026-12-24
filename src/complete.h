#pragma once

#include <stdbool.h>
#include <stdint.h>

#define RP_SUFFIX_MAX 16

bool rp_words_init(void);

/* Single prediction worker only. Pass the next-symbol log probabilities after
 * the prefix. The caller provides RP_SUFFIX_MAX + 1 bytes for the suffix. */
unsigned rp_complete(const char *prefix, uint8_t length, const float *scores,
                     char *out, bool (*cancelled)(void));
