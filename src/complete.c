#include "complete.h"
#include "keys.h"
#include "model.h"
#include "ruwords.h"
#include "words.h"

#include <math.h>
#include <string.h>

extern const uint8_t ms_words_data[];

#define MAX_OPTIONS 40

static bool ready;
/* The block decoder has no user data parameter. Only the model worker
 * enters the reader. Never keep a pointer to a decoded word. */
static struct {
    const char *prefix;
    uint8_t length, count;
    bool skip;
    char suffix[MAX_OPTIONS][RP_SUFFIX_MAX + 1];
    uint8_t tier[MAX_OPTIONS];
} choices;

bool rp_words_init(void) {
    ready = kb_words_open(ms_words_data) && rp_ru_init();
    return ready;
}

static void collect(const char *word, uint8_t length, uint8_t tier) {
    if (choices.skip || length < choices.length ||
        memcmp(word, choices.prefix, choices.length) != 0) return;
    /* A complete word or too many alternatives should leave Tab alone.
     * Do not bias the result toward the beginning of a dictionary block. */
    if (length == choices.length || choices.count == MAX_OPTIONS) {
        choices.skip = true;
        return;
    }
    unsigned n = length - choices.length;
    if (n > RP_SUFFIX_MAX) return;
    word += choices.length;
    for (unsigned i = 0; i < n; ++i) {
        if (!rp_symbol(word[i]) || word[i] == ' ') return;
    }
    choices.tier[choices.count] = tier;
    char *suffix = choices.suffix[choices.count++];
    memcpy(suffix, word, n);
    suffix[n] = '\0';
}

static void english_word(const char *word, uint8_t length) {
    collect(word, length, 0);
}

/* Greedy constrained decoding. Each distinct legal letter competes once,
 * regardless of how many dictionary words share it. A space scores a
 * possible word boundary but is never appended to the suggestion. */
static unsigned rank(const float *scores, char *out, bool (*cancelled)(void)) {
    float next[MS_SYMBOLS];
    float confidence = 1.0f;
    for (unsigned n = 0; n <= RP_SUFFIX_MAX; ++n) {
        if (cancelled && cancelled()) return 0;
        uint8_t weight[MS_SYMBOLS] = {0};
        unsigned best = 0;
        /* Bias each branch by its most frequent remaining word. Use
         * log(2) per tier, softer than the 4x steps in the source counts. */
        const float bonus = 0.69314718f;
        float highest = 0;
        for (unsigned i = 0; i < choices.count; ++i) {
            const char *s = choices.suffix[i];
            if (memcmp(s, out, n) != 0) continue;
            unsigned symbol = rp_symbol(s[n] ? s[n] : ' ');
            if (weight[symbol] > choices.tier[i]) continue;
            weight[symbol] = choices.tier[i] + 1;
            float value = scores[symbol] + bonus * choices.tier[i];
            if (!best || value > highest) {
                best = symbol;
                highest = value;
            }
        }
        /* A long, unique prefix gives stronger evidence than a single
         * predicted letter. Still reject extremely unlikely continuations. */
        float floor = choices.count == 1 && choices.length >= 5 ? -4.6f : -2.5f;
        if (!best || !(scores[best] >= (n ? -7.5f : floor))) return 0;
        float total = 1.0f;
        for (unsigned i = 0; i < MS_SYMBOLS; ++i) {
            if (weight[i] && i != best) {
                total += expf(scores[i] + bonus * (weight[i] - 1) - highest);
            }
        }
        confidence /= total;
        if (!(confidence >= 0.55f)) return 0;
        if (best == rp_symbol(' ')) return n;
        if (ms_length() >= MS_CONTEXT || n == RP_SUFFIX_MAX) return 0;
        out[n] = rp_key_from_symbol(best);
        ms_step(best, next);
        scores = next;
    }
    return 0;
}

unsigned rp_complete(const char *prefix, uint8_t length, const float *scores,
                     char *out, bool (*cancelled)(void)) {
    if (!out) return 0;
    out[0] = '\0';
    const uint8_t base = ms_length();
    if (!ready || !prefix || !scores || length < 3 || length > 16 ||
        base <= length || base >= MS_CONTEXT) return 0;
    bool latin = true;
    for (unsigned i = 0; i < length; ++i) {
        if (!rp_symbol(prefix[i]) || prefix[i] == ' ') return 0;
        if (prefix[i] < 'a' || prefix[i] > 'z') latin = false;
    }
    choices.prefix = prefix;
    choices.length = length;
    unsigned result = 0;
    if (latin) {
        uint16_t first, end;
        kb_words_span(prefix[0], &first, &end);
        for (uint16_t block = first; block < end; ++block) {
            if (cancelled && cancelled()) goto done;
            kb_words_read_block(block, english_word);
            if (choices.skip) goto done;
        }
    }
    /* A physical prefix can be a valid start in both dictionaries. Refuse
     * cross-layout collisions instead of silently completing the wrong word. */
    unsigned english = choices.count;
    rp_ru_lookup(prefix, length, collect, cancelled);
    if (choices.skip || (english && choices.count != english)) goto done;
    if (choices.count) result = rank(scores, out, cancelled);
done:
    ms_truncate(base);
    memset(&choices, 0, sizeof choices);
    out[result] = '\0';
    return result;
}
