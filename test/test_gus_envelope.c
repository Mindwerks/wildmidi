/* assert-based test for GUS patch envelope rates.
 *
 * Envelope rate bytes 0, 64, 128 and 192 index a 0.0 entry in
 * env_time_table. The rate used to be 4194303 / (rate * 0.0) cast to
 * int32_t, which is undefined (INT_MIN on x86), so the loader's fallback
 * for a zero rate never ran and the sample got a negative envelope rate.
 * Every rate must come out positive. */
#undef NDEBUG /* the asserts are the test; keep them in a Release build */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "sample.h"

struct _sample *_WM_load_gus_pat(const char *filename, int fix_release);

#define PAT_NAME "test_gus_envelope.pat"
#define DATA_LEN 16

static void put32(uint8_t *p, uint32_t v) {
    p[0] = v & 0xff; p[1] = (v >> 8) & 0xff; p[2] = (v >> 16) & 0xff; p[3] = v >> 24;
}

int main(void) {
    uint8_t pat[239 + 96 + DATA_LEN];
    uint8_t *h = pat + 239;
    struct _sample *s;
    FILE *f;
    int i;

    _WM_SampleRate = 32072;

    memset(pat, 0, sizeof(pat));
    memcpy(pat, "GF1PATCH110\0ID#000002", 21);
    pat[198] = 1;                 /* one sample */
    put32(h + 8, DATA_LEN);       /* data length, no loop */
    h[20] = 0x44; h[21] = 0xac;   /* 44100 Hz */
    put32(h + 30, 261626);        /* root frequency */
    h[55] = SAMPLE_ENVELOPE;      /* 8-bit signed, envelope */
    h[56] = 60; h[59] = 4;        /* scale frequency 60, factor 1024 */
    h[37] = 0;   h[38] = 64;  h[39] = 128;  /* the four 0.0 table entries ... */
    h[40] = 192; h[41] = 63;  h[42] = 1;    /* ... and two ordinary ones */
    for (i = 0; i < 6; i++) h[43 + i] = 255;
    for (i = 0; i < DATA_LEN; i++) h[96 + i] = (uint8_t)(i * 8);

    f = fopen(PAT_NAME, "wb");
    assert(f != NULL);
    assert(fwrite(pat, 1, sizeof(pat), f) == sizeof(pat));
    fclose(f);

    s = _WM_load_gus_pat(PAT_NAME, 0);
    remove(PAT_NAME);
    assert(s != NULL);
    for (i = 0; i < 7; i++)
        assert(s->env_rate[i] > 0);

    free(s->data);
    free(s);
    return 0;
}
