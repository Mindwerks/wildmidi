/* assert-based test for the MUS and XMI to MIDI converters on hostile input.
 *
 * Each input is copied into an exact-size heap buffer, so a read one byte
 * past the end is caught by AddressSanitizer (build with -fsanitize=address).
 * Without ASan the test still checks the converters accept or reject cleanly.
 *
 * GHSA-6c2j-mq49-443j:
 * - a MUS delay of 2^28 ticks or more overran the converter's stack buffer
 *   while encoding it as a MIDI delta;
 * - MUS events and delays cut off by the end of the file were read past it;
 * - an XMI SysEx or meta event longer than the rest of the file was copied
 *   from past its end into the MIDI output;
 * - an XMI note length cut off by the end of the file, or a header claiming
 *   more tracks than the file holds, read past it;
 * - an XMI program change above 127 indexed past the MT-32 mapping tables;
 * - an input shorter than a format's magic was compared past its end. */
#undef NDEBUG /* the asserts are the test; keep them in a Release build */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "mus2mid.h"
#include "xmi2mid.h"
#include "wm_error.h"
#include "wildmidi_lib.h"

/* MUS header for a score of len bytes right after it, no instruments */
#define MUS_HDR(len) 'M','U','S',0x1a, (len),0, 16,0, 1,0, 0,0, 0,0, 0,0

/* note on with a delay of 0xff 0xff 0xff 0xff 0x7f, a second note on */
static const uint8_t mus_huge_delay[] = {
    MUS_HDR(10), 0x90,0x3c, 0xff,0xff,0xff,0xff,0x7f, 0x10,0x3c, 0x60
};
/* the same with a 2^21 tick delay, which fits a 4-byte MIDI delta */
static const uint8_t mus_long_delay[] = {
    MUS_HDR(9), 0x90,0x3c, 0x81,0x80,0x80,0x00, 0x10,0x3c, 0x60
};
/* a note off whose note number is past the end of the file */
static const uint8_t mus_event_eof[] = { MUS_HDR(4), 0x90,0x3c, 0x05, 0x00 };
/* a note on whose volume byte is past the end of the file */
static const uint8_t mus_volume_eof[] = { MUS_HDR(4), 0x90,0x3c, 0x05, 0x10,0xbc };
/* a delay whose VLQ never terminates */
static const uint8_t mus_delay_eof[] = { MUS_HDR(4), 0x80,0x3c, 0xff,0xff };
/* an end event, then a note off cut off by the end of the file */
static const uint8_t mus_end_then_eof[] = { MUS_HDR(4), 0x10,0x3c, 0x60, 0x00 };

/* XDIR/CAT/FORM XMID headers around one EVNT chunk of evlen bytes */
#define XMI_HDR(tracks, evlen) \
    'F','O','R','M', 0,0,0,0x0e, 'X','D','I','R','I','N','F','O', 0,0,0,2, (tracks),0, \
    'C','A','T',' ', 0,0,0,0, 'X','M','I','D', \
    'F','O','R','M', 0,0,0,(evlen) + 12, 'X','M','I','D', \
    'E','V','N','T', 0,0,0,(evlen)
/* a SysEx claiming 127 bytes with two left */
static const uint8_t xmi_sysex_long[] = { XMI_HDR(1, 4), 0xf0, 0x7f, 0x01, 0x02 };
/* a text meta event claiming 127 bytes with two left */
static const uint8_t xmi_meta_long[] = { XMI_HDR(1, 5), 0xff, 0x01, 0x7f, 0x01, 0x02 };
/* a note on whose length VLQ is cut off */
static const uint8_t xmi_notelen_eof[] = { XMI_HDR(1, 4), 0x90, 0x3c, 0x40, 0x81 };
/* two tracks announced, one present, three bytes after it */
static const uint8_t xmi_missing_track[] = {
    XMI_HDR(2, 4), 0x90, 0x3c, 0x40, 0x01, 'F','O','R'
};
/* program change 0xff */
static const uint8_t xmi_prog_high[] = { XMI_HDR(1, 5), 0xc0, 0xff, 0xff, 0x2f, 0x00 };

static uint8_t *exact_copy(const uint8_t *data, uint32_t size) {
    uint8_t *exact = malloc(size);
    assert(exact != NULL);
    memcpy(exact, data, size);
    return exact;
}

static int mus(const uint8_t *data, uint32_t size, uint8_t **mid, uint32_t *midsize) {
    uint8_t *exact = exact_copy(data, size);
    int ret = _WM_mus2midi(exact, size, mid, midsize, 0);
    free(exact);
    return ret;
}

static int xmi(const uint8_t *data, uint32_t size, uint32_t convert_type) {
    uint8_t *exact = exact_copy(data, size);
    uint8_t *mid = NULL;
    uint32_t midsize = 0;
    int ret = _WM_xmi2midi(exact, size, &mid, &midsize, convert_type);
    free(exact);
    free(mid);
    return ret;
}

static const uint8_t eot[] = { 0xff, 0x2f, 0x00 };

/* the track ends in exactly one End-of-Track */
static int ends_once(const uint8_t *mid, uint32_t size) {
    uint32_t i, n = 0;
    for (i = 0; i + 3 <= size; i++) {
        if (!memcmp(mid + i, eot, 3))
            n++;
    }
    return (n == 1 && size >= 3 && !memcmp(mid + size - 3, eot, 3));
}

static int contains(const uint8_t *hay, uint32_t haylen,
                    const uint8_t *needle, uint32_t len) {
    uint32_t i;
    for (i = 0; i + len <= haylen; i++) {
        if (!memcmp(hay + i, needle, len))
            return 1;
    }
    return 0;
}

#define MUS(a, mid, size) mus((a), sizeof(a), (mid), (size))
#define XMI(a, type) xmi((a), sizeof(a), (type))

int main(void) {
    static const uint8_t long_delta[] = { 0x81, 0x80, 0x80, 0x00, 0x90 };
    uint8_t *mid;
    uint32_t size;

    assert(MUS(mus_huge_delay, &mid, &size) == -1);
    assert(mid == NULL);

    assert(MUS(mus_long_delay, &mid, &size) == 0);
    assert(contains(mid, size, long_delta, sizeof(long_delta)));
    free(mid);

    /* running out of data ends the song with an End-of-Track */
    assert(MUS(mus_event_eof, &mid, &size) == 0);
    assert(ends_once(mid, size));
    free(mid);
    assert(MUS(mus_volume_eof, &mid, &size) == 0);
    assert(ends_once(mid, size));
    free(mid);
    assert(MUS(mus_delay_eof, &mid, &size) == 0);
    assert(ends_once(mid, size));
    free(mid);
    assert(MUS(mus_end_then_eof, &mid, &size) == 0);
    assert(ends_once(mid, size));
    free(mid);

    assert(XMI(xmi_sysex_long, XMIDI_CONVERT_NOCONVERSION) == -1);
    assert(XMI(xmi_meta_long, XMIDI_CONVERT_NOCONVERSION) == -1);
    assert(XMI(xmi_notelen_eof, XMIDI_CONVERT_NOCONVERSION) == -1);
    assert(XMI(xmi_missing_track, XMIDI_CONVERT_NOCONVERSION) == -1);

    assert(XMI(xmi_prog_high, XMIDI_CONVERT_MT32_TO_GM) == 0);
    assert(XMI(xmi_prog_high, XMIDI_CONVERT_MT32_TO_GS) == 0);

    {
        uint8_t *tiny = exact_copy((const uint8_t *) "FO", 2);
        assert(WildMidi_ConvertBufferToMidi(tiny, 2, &mid, &size) == -1);
        free(tiny);
    }

    free(_WM_Global_ErrorS);
    return 0;
}
