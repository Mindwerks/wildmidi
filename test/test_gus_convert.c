/* assert-based test for the GUS patch sample converters.
 *
 * Loads one-sample patches with every combination of the 16-bit,
 * unsigned, loop, ping-pong and reverse mode bits and every loop of a
 * few short samples, with the sample data at the end of the file.
 * AddressSanitizer catches converters reading or writing past their
 * buffers (build with -fsanitize=address); the asserts check the
 * converted data against a simple model. */
#undef NDEBUG /* the asserts are the test; keep them in a Release build */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "sample.h"

struct _sample *_WM_load_gus_pat(const char *filename, int fix_release);

#define PAT_NAME "test_gus_convert.pat"
#define MAX_N 7

static void put32(uint8_t *p, uint32_t v) {
    p[0] = v & 0xff; p[1] = (v >> 8) & 0xff; p[2] = (v >> 16) & 0xff; p[3] = v >> 24;
}

static struct _sample *load(uint8_t modes, uint32_t len, uint32_t ls,
                            uint32_t le, const uint8_t *data) {
    uint8_t pat[239 + 96 + 2 * MAX_N];
    uint8_t *h = pat + 239;
    struct _sample *s;
    FILE *f;

    assert(len <= 2 * MAX_N);
    memset(pat, 0, sizeof(pat));
    memcpy(pat, "GF1PATCH110\0ID#000002", 21);
    pat[198] = 1;
    put32(h + 8, len);
    put32(h + 12, ls);
    put32(h + 16, le);
    h[20] = 0x44; h[21] = 0xac;   /* 44100 Hz */
    put32(h + 30, 261626);
    h[55] = modes;
    h[56] = 60; h[59] = 4;
    memcpy(h + 96, data, len);

    f = fopen(PAT_NAME, "wb");
    assert(f != NULL);
    assert(fwrite(pat, 1, 239 + 96 + len, f) == 239 + 96 + len);
    fclose(f);
    s = _WM_load_gus_pat(PAT_NAME, 0);
    remove(PAT_NAME);
    return s;
}

static void check_loop(const struct _sample *s) {
    if (s->modes & SAMPLE_LOOP) {
        assert(s->loop_start < s->loop_end);
        assert(s->loop_end >> 10 <= s->data_length >> 10);
    }
}

static void free_sample(struct _sample *s) {
    free(s->data);
    free(s);
}

/* a ping-pong loop [s, e] is unrolled to x[0..e] x[e-1..s] x[s+1..n-1];
 * a reverse one the same way on the reversed sample */
static uint32_t expect(int16_t *out, const int16_t *x, uint32_t n,
                       uint32_t s, uint32_t e, int pp, int rev) {
    int16_t y[MAX_N];
    uint32_t i, k = 0;

    for (i = 0; i < n; i++)
        y[i] = rev ? x[n - 1 - i] : x[i];
    if (!pp) {
        memcpy(out, y, n * sizeof(*y));
        return n;
    }
    if (rev) {
        i = s;
        s = n - 1 - e;
        e = n - 1 - i;
    }
    for (i = 0; i <= e; i++) out[k++] = y[i];
    for (i = e; i-- > s;) out[k++] = y[i];
    for (i = s + 1; i < n; i++) out[k++] = y[i];
    return k;
}

static void test_model(uint8_t modes, uint32_t n, uint32_t ls, uint32_t le) {
    int bits16 = modes & SAMPLE_16BIT;
    uint8_t raw[2 * MAX_N];
    int16_t x[MAX_N], out[3 * MAX_N];
    uint32_t i, k, e = le;
    int pp = 0;
    struct _sample *s;

    for (i = 0; i < n; i++) {
        uint16_t w = (uint16_t)(i * 4099 + 123);
        if (bits16) {
            raw[2 * i] = w & 0xff;
            raw[2 * i + 1] = (w >> 8) ^ ((modes & SAMPLE_UNSIGNED) ? 0x80 : 0);
            x[i] = (int16_t)w;
        } else {
            raw[i] = (w >> 8) ^ ((modes & SAMPLE_UNSIGNED) ? 0x80 : 0);
            x[i] = (int16_t)(w & 0xff00);
        }
    }

    if (modes & SAMPLE_PINGPONG) {
        if (e == n)
            e--;
        pp = ls < e;
    }
    k = expect(out, x, n, ls, e, pp, modes & SAMPLE_REVERSE);

    s = bits16 ? load(modes, 2 * n, 2 * ls, 2 * le, raw)
               : load(modes, n, ls, le, raw);
    assert(s != NULL);
    assert(s->data_length >> 10 == k);
    for (i = 0; i < k; i++)
        assert(s->data[i] == out[i]);
    check_loop(s);
    free_sample(s);
}

int main(void) {
    uint8_t raw[2 * MAX_N];
    uint32_t modes, n, ls, le, i;
    struct _sample *s;

    _WM_SampleRate = 32072;

    for (i = 0; i < sizeof(raw); i++)
        raw[i] = (uint8_t)(i * 37 + 11);

    for (modes = 0; modes < 0x20; modes++) {
        /* every loop of samples up to MAX_N long */
        for (n = 1; n <= MAX_N; n++)
            for (le = 0; le <= n; le++)
                for (ls = 0; ls <= le; ls++)
                    test_model((uint8_t)modes, n, ls, le);

        /* any byte lengths and loop points, odd ones included */
        for (n = 1; n <= 2 * MAX_N; n++)
            for (le = 0; le <= n; le++)
                for (ls = 0; ls <= n; ls++) {
                    s = load((uint8_t)modes, n, ls, le, raw);
                    if (s == NULL)
                        continue;
                    for (i = 0; i <= s->data_length >> 10; i++)
                        (void)*(volatile int16_t *)&s->data[i];
                    check_loop(s);
                    free_sample(s);
                }
    }
    return 0;
}
