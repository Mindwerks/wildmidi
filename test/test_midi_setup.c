/* assert-based tests for MIDI event setup and _WM_Event2Midi().
 *
 * Build with -fsanitize=address,undefined: some of these only show as a
 * sanitizer report (silence strip running off the events, a float to
 * uint32_t overflow, a leaked copyright string). */
#undef NDEBUG /* the asserts are the test; keep them in a Release build */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "wildmidi_lib.h"
#include "internal_midi.h"
#include "f_midi.h"
#include "f_xmidi.h"

#define MTHD(type, div) 'M','T','h','d', 0,0,0,6, 0,type, 0,1, (div) >> 8, (div) & 0xff
#define MTRK(len) 'M','T','r','k', 0,0,0,len

/* SMPTE offset, two copyright notices, no note on */
static const uint8_t smpte[] = {
    MTHD(0, 96), MTRK(23),
    0, 0xff,0x54,5, 1,2,3,4,5,
    0, 0xff,0x02,1,'A', 0, 0xff,0x02,1,'B',
    0, 0xff,0x2f,0
};

/* a tempo of 0, then a note 96 ticks later */
static const uint8_t tempo0[] = {
    MTHD(0, 96), MTRK(19),
    0, 0xff,0x51,3, 0,0,0,
    0x60, 0x90,0x3c,0x40, 0x60, 0x80,0x3c,0x40,
    0, 0xff,0x2f,0
};

/* a long delta, then a slow tempo before a short one */
static const uint8_t stale_delta[] = {
    MTHD(0, 96), MTRK(20),
    0, 0xc0,0,
    0x84,0xa5,0xa8,0x40, 0xff,0x51,3, 0xff,0xff,0xff,
    1, 0xc0,1,
    0, 0xff,0x2f,0
};

/* more than 2^32 ticks between two events */
static const uint8_t huge_delta[] = {
    MTHD(0, 0x7fff), MTRK(20),
    0, 0xff,0x7f,0,
    0x89,0x80,0x80,0x80,0, 0xff,0x7f,0,
    0x89,0x80,0x80,0x80,0, 0xff,0x2f,0
};

/* two EVNT chunks (type 2), neither with an end of track */
static const uint8_t xmi_noeot[] = {
    'F','O','R','M', 0,0,0,13, 'X','D','I','R','I','N','F','O', 0,0,0,2, 2,
    'C','A','T',' ', 0,0,0,48, 'X','M','I','D',
    'F','O','R','M', 0,0,0,14, 'X','M','I','D','E','V','N','T', 0,0,0,2, 0xc0,0,
    'F','O','R','M', 0,0,0,14, 'X','M','I','D','E','V','N','T', 0,0,0,2, 0xc0,1
};

static int contains(const uint8_t *buf, uint32_t size, const uint8_t *s, uint32_t n) {
    uint32_t i;
    for (i = 0; i + n <= size; i++)
        if (memcmp(buf + i, s, n) == 0) return 1;
    return 0;
}

static void to_midi(struct _mdi *mdi, const uint8_t *s, uint32_t n) {
    uint8_t *out = NULL;
    uint32_t out_size;
    assert(_WM_Event2Midi(mdi, &out, &out_size) == 0);
    assert(contains(out, out_size, s, n));
    free(out);
}

int main(void) {
    static const uint8_t smpte_out[] = { 0xff,0x54,5, 1,2,3,4,5 };
    static const uint8_t tempo0_out[] = { 0xff,0x51,3, 0,0,0, 0x60, 0x90 };
    struct _mdi *mdi;
    uint8_t *out;
    uint32_t out_size;

    _WM_SampleRate = 44100;

    _WM_MixerOptions = WM_MO_STRIPSILENCE;
    mdi = _WM_ParseNewMidi(smpte, sizeof(smpte));
    _WM_MixerOptions = 0;
    assert(mdi != NULL);
    assert(strcmp(mdi->extra_info.copyright, "A\nB") == 0);
    to_midi(mdi, smpte_out, sizeof(smpte_out));
    _WM_freeMDI(mdi);

    mdi = _WM_ParseNewMidi(tempo0, sizeof(tempo0));
    assert(mdi != NULL);
    to_midi(mdi, tempo0_out, sizeof(tempo0_out));
    _WM_freeMDI(mdi);

    mdi = _WM_ParseNewMidi(stale_delta, sizeof(stale_delta));
    assert(mdi != NULL);
    _WM_freeMDI(mdi);

    mdi = _WM_ParseNewMidi(huge_delta, sizeof(huge_delta));
    assert(mdi != NULL);
    assert(_WM_Event2Midi(mdi, &out, &out_size) == -1);
    _WM_freeMDI(mdi);

    mdi = _WM_ParseNewXmi(xmi_noeot, sizeof(xmi_noeot));
    assert(mdi != NULL && mdi->is_type2);
    assert(_WM_Event2Midi(mdi, &out, &out_size) == 0);
    assert(out[9] == 2 && out[11] == 1);
    assert(out[18] == 0 && out[19] == 0 && out[20] == 0 && out[21] == out_size - 22);
    assert(memcmp(out + out_size - 3, "\xff\x2f\0", 3) == 0);
    free(out);
    _WM_freeMDI(mdi);
    return 0;
}
