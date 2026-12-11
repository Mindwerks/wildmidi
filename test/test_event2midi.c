/* assert-based test for _WM_Event2Midi() output sizing.
 *
 * GHSA-wrc2-gjfj-7r54 (FZ-0050): the output buffer was sized as 12 bytes per
 * event, but text meta events are copied in whole, so a long one wrote past
 * it. Build with -fsanitize=address to catch the overflow itself; without
 * ASan the test still checks the text arrives intact. */
#undef NDEBUG /* the asserts are the test; keep them in a Release build */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "wildmidi_lib.h"
#include "internal_midi.h"
#include "f_midi.h"

/* type 0, one track: a text event of text_len bytes, then end of track */
static uint8_t *make_midi(uint32_t text_len, uint32_t *size) {
    uint32_t track_len = 5 + text_len + 4;
    uint8_t *m, *t;
    assert(text_len < 0x4000);
    *size = 14 + 8 + track_len;
    m = malloc(*size);
    assert(m != NULL);
    memcpy(m, "MThd\0\0\0\6\0\0\0\1\0\x60", 14);
    memcpy(m + 14, "MTrk", 4);
    m[18] = 0; m[19] = 0; m[20] = (track_len >> 8) & 0xff; m[21] = track_len & 0xff;
    t = m + 22;
    t[0] = 0; t[1] = 0xff; t[2] = 0x01;
    t[3] = 0x80 | (text_len >> 7);
    t[4] = text_len & 0x7f;
    memset(t + 5, 'A', text_len);
    memcpy(t + 5 + text_len, "\0\xff\x2f\0", 4);
    return m;
}

static void round_trip(uint32_t text_len) {
    uint32_t in_size, out_size = 0;
    uint8_t *in = make_midi(text_len, &in_size);
    uint8_t *out = NULL;
    struct _mdi *mdi = _WM_ParseNewMidi(in, in_size);
    uint32_t i, run = 0, longest = 0;
    assert(mdi != NULL);
    assert(_WM_Event2Midi(mdi, &out, &out_size) == 0);
    assert(out != NULL && out_size > 22);
    assert(memcmp(out, "MThd", 4) == 0 && memcmp(out + 14, "MTrk", 4) == 0);
    for (i = 0; i < out_size; i++) {
        run = (out[i] == 'A') ? run + 1 : 0;
        if (run > longest) longest = run;
    }
    assert(longest == text_len);
    free(out);
    _WM_freeMDI(mdi);
    free(in);
}

int main(void) {
    _WM_SampleRate = 32072;
    round_trip(5);
    round_trip(200);
    round_trip(5000);
    return 0;
}
