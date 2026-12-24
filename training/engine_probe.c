/* Replay token IDs against the unmodified firmware engine in a separate process. */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "model.h"
#include "probe_data.h"

_Static_assert(sizeof(float) == sizeof(uint32_t), "Expected binary32 scores");

int main(void) {
    if (!ms_open(packed)) return 1;
    for (size_t t = 0; t < sizeof(tokens); ++t) {
        if (tokens[t] == MS_SYMBOLS) {
            ms_truncate(0);
            continue;
        }
        if (tokens[t] > MS_SYMBOLS || ms_length() >= MS_CONTEXT) return 2;
        float next[MS_SYMBOLS];
        ms_step(tokens[t], next);
        /* Return exact score bits even with a C library that omits float I/O. */
        for (size_t i = 0; i < MS_SYMBOLS; ++i) {
            uint32_t bits;
            memcpy(&bits, &next[i], sizeof(bits));
            printf("%08" PRIx32, bits);
        }
        putchar('\n');
    }
    return 0;
}
