#pragma once

#include <stdbool.h>
#include <stdint.h>

bool rp_ru_init(void);

/* The visitor must consume the physical-key word during the callback.
 * A match may be exactly the prefix. No NUL terminator is provided.
 * The last callback argument is the frequency tier from 0 to 3. */
void rp_ru_lookup(const char *prefix, uint8_t length, void (*visit)(const char *, uint8_t, uint8_t),
                  bool (*cancelled)(void));
