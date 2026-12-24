#pragma once

#include <stdint.h>

/* Canonical spellings are unshifted US keycaps. These seven positions are
 * letters on the standard Russian layout. Symbols follow training/corpus.py.
 * The last column is the base ANSI position, before the LED chain mapping. */
static const struct {
    char key;
    uint8_t hid, symbol, position;
} rp_extra[] = {
    {'`', 0x35, 15, 15},
    {'[', 0x2f, 13, 41},
    {']', 0x30, 14, 42},
    {';', 0x33,  3, 54},
    {'\'', 0x34, 10, 55},
    {',', 0x36, 12, 68},
    {'.', 0x37, 11, 69},
};

enum { RP_EXTRA_COUNT = sizeof rp_extra / sizeof rp_extra[0] };

static inline char rp_key_from_hid(uint32_t hid) {
    if (hid >= 4 && hid <= 29) return (char)('a' + hid - 4);
    if (hid == 0x2c) return ' ';
    for (unsigned i = 0; i < RP_EXTRA_COUNT; ++i) {
        if (hid == rp_extra[i].hid) return rp_extra[i].key;
    }
    return 0;
}

static inline uint8_t rp_key_hid(char key) {
    if (key >= 'a' && key <= 'z') return 4 + key - 'a';
    if (key == ' ') return 0x2c;
    for (unsigned i = 0; i < RP_EXTRA_COUNT; ++i) {
        if (key == rp_extra[i].key) return rp_extra[i].hid;
    }
    return 0;
}

static inline uint8_t rp_symbol(char key) {
    if (key >= 'a' && key <= 'z') return 17 + key - 'a';
    if (key == ' ') return 9;
    for (unsigned i = 0; i < RP_EXTRA_COUNT; ++i) {
        if (key == rp_extra[i].key) return rp_extra[i].symbol;
    }
    return 0;
}

static inline char rp_key_from_symbol(unsigned symbol) {
    if (symbol >= 17 && symbol <= 42) return (char)('a' + symbol - 17);
    if (symbol == 9) return ' ';
    for (unsigned i = 0; i < RP_EXTRA_COUNT; ++i) {
        if (symbol == rp_extra[i].symbol) return rp_extra[i].key;
    }
    return 0;
}
