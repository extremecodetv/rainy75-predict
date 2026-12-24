/* Compare every prefix of the packed model's RU list with a flat reference.
 * The reference is linked into this standalone test only. */
#include "ruwords.h"
#include "ru_reference.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned next, end;

static void check(const char *text, uint8_t n, uint8_t tier) {
    assert(next < end);
    assert(n == strlen(expected[next].text));
    assert(!memcmp(expected[next].text, text, n) && expected[next].tier == tier);
    ++next;
}

static bool abort_lookup(void) { return true; }

int main(void) {
    const unsigned count = sizeof expected / sizeof expected[0];
    assert(rp_ru_init());
    rp_ru_lookup("g", 1, check, abort_lookup);
    rp_ru_lookup("", 0, check, NULL);
    rp_ru_lookup("zzzxxx", 6, check, NULL);
    rp_ru_lookup("aaaaaaaaaaaaaaaaa", 17, check, NULL);
    unsigned tested = 0;
    for (unsigned length = 1; length <= 16; ++length) {
        for (unsigned i = 0; i < count; i = end) {
            end = i + 1;
            const char *prefix = expected[i].text;
            if (strlen(prefix) < length) continue;
            while (end < count && !memcmp(prefix, expected[end].text, length)) ++end;
            next = i;
            rp_ru_lookup(prefix, length, check, NULL);
            assert(next == end);
            ++tested;
        }
    }
    printf("RU lookup passed: %u words, %u distinct prefixes including frequency tiers.\n",
           count, tested);
    return 0;
}
