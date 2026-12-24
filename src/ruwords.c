/* Read RUK2 directly from flash. See scripts/ruwords.py for the packer. */
#include "ruwords.h"
#include <string.h>

extern const uint8_t ms_ru_data[];
extern const uint32_t ms_ru_size;

enum { BLOCK = 32, MAX_WORD = 16 };

static unsigned read16(unsigned offset) {
    return ms_ru_data[offset] | ((unsigned)ms_ru_data[offset + 1] << 8);
}

static unsigned start(unsigned block) {
    return read16(6 + 2 * block);
}

bool rp_ru_init(void) {
    if (ms_ru_size < 8 || ms_ru_size > UINT16_MAX || memcmp(ms_ru_data, "RUK2", 4)) return false;
    unsigned blocks = (read16(4) + BLOCK - 1) / BLOCK;
    unsigned header = 6 + 2 * (blocks + 1);
    if (!blocks || header >= ms_ru_size || start(0) != header || start(blocks) != ms_ru_size)
        return false;
    for (unsigned i = 0; i < blocks; ++i) {
        if (start(i) >= start(i + 1)) return false;
    }
    return true;
}

struct reader {
    unsigned bit, end;
};

static unsigned take(struct reader *r, unsigned n) {
    unsigned pos = r->bit / 8, shift = r->bit % 8;
    r->bit += n;
    if (r->bit > r->end) return 0;
    unsigned value = ms_ru_data[pos];
    if (shift + n > 8) value |= (unsigned)ms_ru_data[pos + 1] << 8;
    return (value >> shift) & ((1u << n) - 1);
}

static uint8_t decode(struct reader *r, char *word, uint8_t previous, uint8_t *tier) {
    static const char keys[] = "abcdefghijklmnopqrstuvwxyz[;',.\x60]";
    unsigned shared = take(r, 4);
    unsigned length = shared + take(r, 4) + 1;
    *tier = take(r, 2);
    if (shared > previous || length > MAX_WORD || length < 3) return 0;
    for (unsigned i = shared; i < length; ++i) {
        unsigned code = take(r, 5);
        if (code == 31) code += take(r, 1);
        word[i] = keys[code];
    }
    return r->bit <= r->end ? length : 0;
}

static struct reader open_block(unsigned i) {
    return (struct reader){start(i) * 8, start(i + 1) * 8};
}

void rp_ru_lookup(const char *prefix, uint8_t length, void (*visit)(const char *, uint8_t, uint8_t),
                  bool (*cancelled)(void)) {
    if (!length || length > MAX_WORD || !prefix || !visit) return;
    unsigned count = read16(4), blocks = (count + BLOCK - 1) / BLOCK;
    char word[MAX_WORD];
    uint8_t tier;

    /* Lower bound on first words. The preceding block may contain the first
     * match, including when a prefix spans more than two blocks. */
    unsigned low = 0, high = blocks;
    while (low < high) {
        if (cancelled && cancelled()) return;
        unsigned mid = (low + high) / 2;
        struct reader r = open_block(mid);
        uint8_t n = decode(&r, word, 0, &tier);
        if (!n) return;
        int cmp = memcmp(word, prefix, n < length ? n : length);
        if (cmp < 0 || (cmp == 0 && n < length)) low = mid + 1;
        else high = mid;
    }

    for (unsigned i = low ? low - 1 : 0; i < blocks; ++i) {
        if (cancelled && cancelled()) return;
        struct reader r = open_block(i);
        uint8_t n = 0;
        for (unsigned j = 0; j < BLOCK && i * BLOCK + j < count; ++j) {
            n = decode(&r, word, n, &tier);
            if (!n) return;
            int cmp = memcmp(word, prefix, n < length ? n : length);
            if (cmp > 0) return;
            if (cmp == 0 && n >= length) visit(word, n, tier);
        }
    }
}
