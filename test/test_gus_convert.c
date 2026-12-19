/* assert-based test for GUS patch sample conversion and loop validation.
 *
 * Loads every sample mode (8/16-bit, signed/unsigned, looped, ping-pong,
 * reverse) over all small lengths and loop points, and checks that whatever
 * loads is safe for the mixer: every frame it can index exists, a looped
 * sample has a non-empty loop, and the pitch divisor is non-zero. Run it
 * under ASan to catch the converters writing or reading out of bounds.
 *
 * GHSA-crc4-wj7m-j8pc: sample rate 0, and a root frequency low enough to make
 * the pitch divisor 0.
 * GHSA-wrc2-gjfj-7r54: 8-bit reverse ping-pong samples written past the
 * buffer, and odd-length 16-bit reverse samples written before it. */
#undef NDEBUG /* the asserts are the test; keep them in a Release build */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "file_io.h"
#include "sample.h"

struct _sample *_WM_load_gus_pat(const char *filename, int fix_release);

static uint8_t *pat;
static uint32_t pat_len;

static void *buffer_pat(const char *filename, uint32_t *size) {
    uint8_t *copy = malloc(pat_len + 1);
    (void)filename;
    assert(copy != NULL);
    memcpy(copy, pat, pat_len);
    copy[pat_len] = 0;
    *size = pat_len;
    return copy;
}

static void free_pat(void *p) {
    free(p);
}

static void put32(uint8_t *p, uint32_t v) {
    p[0] = v & 0xff; p[1] = (v >> 8) & 0xff; p[2] = (v >> 16) & 0xff; p[3] = v >> 24;
}

static void make_pat(uint8_t modes, uint32_t len, uint32_t loop_start, uint32_t loop_end,
                     uint8_t loop_fraction, uint16_t rate, uint32_t freq_root) {
    uint8_t *h;
    uint32_t i;
    free(pat);
    pat_len = 239 + 96 + len;
    pat = calloc(1, pat_len);
    assert(pat != NULL);
    memcpy(pat, "GF1PATCH110\0ID#000002", 21);
    pat[198] = 1;
    h = pat + 239;
    h[7] = loop_fraction;
    put32(h + 8, len);
    put32(h + 12, loop_start);
    put32(h + 16, loop_end);
    h[20] = rate & 0xff; h[21] = rate >> 8;
    put32(h + 30, freq_root);
    h[55] = modes;
    h[56] = 60; h[59] = 4;
    for (i = 0; i < len; i++) h[96 + i] = (uint8_t)(i * 37 + 1);
}

static struct _sample *load(void) {
    return _WM_load_gus_pat("test_gus_convert.pat", 0);
}

static void free_samples(struct _sample *s) {
    while (s) {
        struct _sample *next = s->next;
        free(s->data);
        free(s);
        s = next;
    }
}

static void check_mixer_safe(const struct _sample *s) {
    uint32_t last = s->data_length >> 10, i;
    volatile int32_t sum = 0;
    if ((s->loop_end >> 10) > last) last = s->loop_end >> 10;
    for (i = 0; i <= last + 1; i++) sum += s->data[i];
    if (s->modes & SAMPLE_LOOP) {
        assert(s->loop_start < s->loop_end);
        assert(s->loop_size == s->loop_end - s->loop_start);
        assert((s->loop_end >> 10) <= (s->data_length >> 10));
    }
    assert(s->inc_div != 0);
}

static void sweep_all_modes(void) {
    static const uint8_t fractions[] = { 0x00, 0x0f, 0xf0 };
    uint32_t modes, len, ls, le, f;
    for (modes = 0; modes < 0x20; modes++)
    for (len = 1; len <= 6; len++)
    for (ls = 0; ls <= len + 1; ls++)
    for (le = 0; le <= len + 1; le++)
    for (f = 0; f < sizeof(fractions); f++) {
        struct _sample *s;
        make_pat((uint8_t)modes, len, ls, le, fractions[f], 44100, 261626);
        s = load();
        if (s) check_mixer_safe(s);
        free_samples(s);
    }
}

static void zero_rate_and_root_are_rejected(void) {
    make_pat(0, 16, 0, 0, 0, 0, 261626);
    assert(load() == NULL);
    /* a root this low makes the pitch divisor 0 */
    make_pat(0, 16, 0, 0, 0, 22050, 40);
    assert(load() == NULL);
}

static void empty_loop_is_not_looped(void) {
    struct _sample *s;
    make_pat(SAMPLE_LOOP, 64, 10, 10, 0x00, 44100, 261626);
    s = load();
    assert(s != NULL && !(s->modes & SAMPLE_LOOP));
    free_samples(s);
    /* start fraction past the end fraction inverts an otherwise empty loop */
    make_pat(SAMPLE_LOOP, 64, 10, 10, 0x0f, 44100, 261626);
    s = load();
    assert(s != NULL && !(s->modes & SAMPLE_LOOP));
    free_samples(s);
}

/* Forward ping-pong unrolls to: frames up to the loop end, back down to the
 * loop start, up to the loop end again, then the tail. */
static void ping_pong_layout(void) {
    static const int order[] = { 0, 1, 2, 3, 4, 5, 4, 3, 2, 3, 4, 5, 6, 7 };
    struct _sample *s;
    int i;
    make_pat(SAMPLE_LOOP | SAMPLE_PINGPONG, 8, 2, 5, 0, 44100, 261626);
    s = load();
    assert(s != NULL);
    assert(s->data_length == 14 << 10);
    assert(s->loop_start == 5 << 10 && s->loop_end == 11 << 10);
    for (i = 0; i < 14; i++)
        assert(s->data[i] == (int16_t)(uint16_t)(((order[i] * 37 + 1) & 0xff) << 8));
    free_samples(s);
}

static int16_t frame16(uint32_t frame) {
    return (int16_t)(uint16_t)(((frame * 2 * 37 + 1) & 0xff)
            | (((frame * 2 + 1) * 37 + 1) & 0xff) << 8);
}

/* 0.5.1 started a 16-bit ping-pong loop at frame 0 one frame late. */
static void ping_pong_16bit_loop_at_first_frame(void) {
    static const int order[] = { 0, 1, 2, 3, 4, 5, 4, 3, 2, 1, 0, 1, 2, 3, 4, 5, 6, 7 };
    struct _sample *s;
    int i;
    make_pat(SAMPLE_16BIT | SAMPLE_LOOP | SAMPLE_PINGPONG, 16, 0, 10, 0, 44100, 261626);
    s = load();
    assert(s != NULL);
    assert(s->data_length == 18 << 10);
    assert(s->loop_start == 5 << 10 && s->loop_end == 15 << 10);
    for (i = 0; i < 18; i++)
        assert(s->data[i] == frame16(order[i]));
    free_samples(s);
}

/* Reversing comes first, mirroring the loop points, then the loop unrolls. */
static void reverse_ping_pong_layout(void) {
    static const int order[] = { 7, 6, 5, 4, 3, 2, 1, 2, 3, 4, 3, 2, 1, 0 };
    struct _sample *s;
    int i;
    make_pat(SAMPLE_LOOP | SAMPLE_PINGPONG | SAMPLE_REVERSE, 8, 2, 5, 0, 44100, 261626);
    s = load();
    assert(s != NULL);
    assert(s->data_length == 14 << 10);
    assert(s->loop_start == 6 << 10 && s->loop_end == 12 << 10);
    for (i = 0; i < 14; i++)
        assert(s->data[i] == (int16_t)(uint16_t)(((order[i] * 37 + 1) & 0xff) << 8));
    free_samples(s);
}

/* The unrolled loop of every ping-pong variant reads the same both ways. */
static void ping_pong_loops_are_palindromes(void) {
    static const uint32_t starts[] = { 0, 2, 6 };
    uint32_t modes, i, k;
    for (modes = SAMPLE_PINGPONG; modes < 0x20; modes++) {
        if (!(modes & SAMPLE_PINGPONG)) continue;
        for (k = 0; k < sizeof(starts) / sizeof(starts[0]); k++) {
            struct _sample *s;
            uint32_t a, b;
            make_pat((uint8_t)(modes | SAMPLE_LOOP), 48, starts[k], 40, 0, 44100, 261626);
            s = load();
            assert(s != NULL);
            a = s->loop_start >> 10;
            b = s->loop_end >> 10;
            assert(b > a);
            for (i = 0; a + i < b - i; i++)
                assert(s->data[a + i] == s->data[b - i]);
            free_samples(s);
        }
    }
}

/* Unrolling can triple the length; the 22.10 fixed-point fields must not wrap. */
static void unrolled_length_must_fit(void) {
    make_pat(SAMPLE_LOOP | SAMPLE_PINGPONG, 2000000, 1, 1999999, 0, 44100, 261626);
    assert(load() == NULL);
}

int main(void) {
    _WM_SampleRate = 44100;
    _WM_BufferFile = buffer_pat;
    _WM_FreeBufferFile = free_pat;

    sweep_all_modes();
    zero_rate_and_root_are_rejected();
    empty_loop_is_not_looped();
    ping_pong_layout();
    ping_pong_16bit_loop_at_first_frame();
    reverse_ping_pong_layout();
    ping_pong_loops_are_palindromes();
    unrolled_length_must_fit();

    free(pat);
    return 0;
}
