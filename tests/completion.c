#include "complete.h"
#include "keys.h"
#include "model.h"
#include "symbols.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void feed(const char *text, float *scores) {
    ms_truncate(0);
    ms_step(KB_BOS, scores);
    while (*text) {
        ms_step(rp_symbol(*text++), scores);
    }
}

static void expect(const char *text, const char *suffix) {
    const char *space = strrchr(text, ' ');
    const char *prefix = space ? space + 1 : text;
    float scores[MS_SYMBOLS], saved[MS_SYMBOLS];
    char out[RP_SUFFIX_MAX + 1] = "stale";
    feed(text, scores);
    uint8_t base = ms_length();
    memcpy(saved, scores, sizeof saved);
    unsigned n = rp_complete(prefix, strlen(prefix), scores, out, NULL);
    printf("Completion [%s] -> [%s]\n", text, out);
    assert(n == strlen(suffix));
    assert(strcmp(out, suffix) == 0);
    assert(ms_length() == base);
    assert(memcmp(scores, saved, sizeof saved) == 0);
}

static uint8_t start;

static bool after_one_step(void) {
    return ms_length() > start;
}

void test_completion(void) {
    assert(rp_words_init());
    expect("tomo", "rrow");
    expect("see you tomo", "rrow");
    expect("keyb", "oard");
    expect("thro", "ugh");
    expect("becau", "se");
    expect("tomorrow", "");
    expect("the", "");
    expect("to", "");
    expect("zxqzz", "");
    expect("comput", "");
    /* Physical QWERTY spellings of Russian prefixes and suffixes. */
    expect("ghbd", "tn");
    expect("ghbdt", "n");
    expect("ghbdtn", "");
    expect("hello world ghbd", "tn");
    expect("ghbdtn see you tomo", "rrow");
    expect("rkfdbf", "nehf");
    expect("ytqhj", "ctnm");
    expect("cgfcb,", "j");
    expect("ghjib", "drf");
    expect("gj;fk", "eqcnf");
    expect("ctujl", "yz");
    expect("rjvgm", ".nth");
    expect("[jhj", "ij");
    expect("gthtrk.", "xtybt");
    expect("hel", "");  /* Both dictionaries have a match. */
    expect("ghj", "");  /* Too many options. */
    expect("cgfcb", ""); /* Already a word. */

    char out[RP_SUFFIX_MAX + 1] = "stale";
    float scores[MS_SYMBOLS], actual[MS_SYMBOLS], expected[MS_SYMBOLS];
    feed("rjvgm", scores);
    start = ms_length();
    assert(!rp_complete("rjvgm", 5, scores, out, after_one_step));
    assert(!out[0] && ms_length() == start);
    ms_step(rp_symbol('.'), actual);
    feed("rjvgm.", expected);
    assert(memcmp(actual, expected, sizeof actual) == 0);
    feed("see you tomo", scores);
    start = ms_length();
    assert(!rp_complete("Tomo", 4, scores, out, NULL));
    assert(!rp_complete("to o", 4, scores, out, NULL));
    assert(!rp_complete("tomo", 4, scores, out, after_one_step));
    assert(!out[0] && ms_length() == start);
    assert(rp_complete("tomo", 4, scores, out, NULL) == 4);
    assert(strcmp(out, "rrow") == 0);

    /* A real key after an aborted and a successful lookup must produce
     * exactly the same logits as if look-ahead had never happened. */
    ms_step(KB_SYMBOL_OF['r' - ' '], actual);
    feed("see you tomor", expected);
    assert(memcmp(actual, expected, sizeof actual) == 0);

    /* A dictionary match alone cannot override a low model score. */
    feed("tomo", scores);
    scores[KB_SYMBOL_OF['r' - ' ']] = -20.0f;
    assert(!rp_complete("tomo", 4, scores, out, NULL));
    assert(!out[0]);

    /* A tie between legitimate continuations of "thro" (through, throw)
     * must not choose one just because the dictionary lists it first. */
    feed("thro", scores);
    scores[KB_SYMBOL_OF['u' - ' ']] = -1.0f;
    scores[KB_SYMBOL_OF['w' - ' ']] = -1.0f;
    assert(!rp_complete("thro", 4, scores, out, NULL));
    assert(!out[0]);

    /* Reserve one step for a four-character suffix to exercise rollback
     * at the cache limit, then check a completely full cache as well. */
    feed("", scores);
    while (ms_length() < MS_CONTEXT - 5) ms_step(KB_SYMBOL_OF[0], scores);
    for (const char *p = "tomo"; *p; ++p) ms_step(rp_symbol(*p), scores);
    assert(!rp_complete("tomo", 4, scores, out, NULL));
    assert(!out[0] && ms_length() == MS_CONTEXT - 1);
    ms_step(KB_SYMBOL_OF['r' - ' '], scores);
    assert(!rp_complete("tomor", 5, scores, out, NULL));
    assert(!out[0] && ms_length() == MS_CONTEXT);
    ms_truncate(0);
}
