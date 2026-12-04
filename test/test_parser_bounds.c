/* assert-based test for parser over-reads on truncated input.
 *
 * Each input is copied into an exact-size heap buffer, so a read one byte
 * past the end is caught by AddressSanitizer (build with -fsanitize=address).
 * Without ASan the test still checks the parsers accept or reject cleanly.
 *
 * GHSA-wf5x-qm25-rf67: type-0 MIDI track of only VLQ continuation bytes.
 * GHSA-98xh-c4wm-qxq9, GHSA-7hpj-m84x-rmvx: MUS score with no end marker.
 * GHSA-7hpj-m84x-rmvx (HMP half): last HMP chunk ends mid-event or mid-delta,
 * or declares a length shorter than its own header.
 * GHSA-q6qq-chjw-j24r: XMI file cut off inside the XDIR header, or right
 * after it with no CAT header. */
#undef NDEBUG /* the asserts are the test; keep them in a Release build */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "wildmidi_lib.h"
#include "internal_midi.h"
#include "f_midi.h"
#include "f_mus.h"
#include "f_hmp.h"
#include "f_xmidi.h"
#include "f_hmi.h"

static const uint8_t midi_type0_vlq[] = {
    'M','T','h','d', 0,0,0,6, 0,0, 0,1, 0,0x60,
    'M','T','r','k', 0,0,0,4, 0xff,0xff,0xff,0xff
};

/* song offset 0: the header itself decodes as no-delay note offs */
static const uint8_t mus_ofs0[] = {
    'M','U','S',0x1a, 0,0, 0,0, 0,0,
    0,0, 0,0, 0,0, 0,0,0,0
};

static const uint8_t mus_fastpath[] = {
    'M','U','S',0x1a, 8,0, 13,0, 1,0,
    0,0, 0,0, 0,0, 0x60, 0,0,0, 0,0,0,0
};

/* note off with a delay whose VLQ never terminates */
static const uint8_t mus_tick_vlq[] = {
    'M','U','S',0x1a, 4,0, 16,0, 1,0,
    0,0, 0,0, 0,0, 0x80,0x3c, 0xff,0xff
};

/* well-formed: one note on, a delay, end of song */
static const uint8_t mus_ok[] = {
    'M','U','S',0x1a, 6,0, 16,0, 1,0,
    0,0, 0,0, 0,0, 0x90,0x3c, 0x0a, 0x60, 0,0
};

/* HMP chunks: number, length, track, delta (0x80 = 0), then events */
static const uint8_t hmp_delta_eof[] = {
    0,0,0,0, 17,0,0,0, 0,0,0,0, 0x80, 0x90,0x3c,0x40, 0x00
};
static const uint8_t hmp_event_eof[] = {
    0,0,0,0, 15,0,0,0, 0,0,0,0, 0x80, 0xb0,0x6e
};
static const uint8_t hmp_len_underflow[] = {
    0,0,0,0, 0,0,0,0, 0,0,0,0, 0x80, 0x90
};
static const uint8_t hmp_ok[] = {
    0,0,0,0, 20,0,0,0, 0,0,0,0, 0x80, 0x90,0x3c,0x40, 0x8a, 0xff,0x2f,0x00
};

/* XMI cut off before the form count byte (18 bytes) */
static const uint8_t xmi_hdr_eof[] = {
    'F','O','R','M', 0,0,0,0x0e, 'X','D','I','R','I','N','F','O', 0,0
};
/* XDIR chunk ends exactly at end of file: no room for the CAT header */
static const uint8_t xmi_no_cat[] = {
    'F','O','R','M', 0,0,0,0x0d, 'X','D','I','R','I','N','F','O',
    0,0,0,2, 1
};

/* XDIR/CAT/FORM XMID headers around one EVNT chunk of evlen bytes */
#define XMI_HDR(evlen) \
    'F','O','R','M', 0,0,0,0x0d, 'X','D','I','R','I','N','F','O', 0,0,0,2, 1, \
    'C','A','T',' ', 0,0,0,0, 'X','M','I','D', \
    'F','O','R','M', 0,0,0,(evlen) + 12, 'X','M','I','D', \
    'E','V','N','T', 0,0,0,(evlen)
/* A note on's length VLQ, or a skipped tempo event, cut off by the end of the
 * EVNT chunk (found while checking GHSA-6232-3wmf-99qf). */
static const uint8_t xmi_notelen_eof[] = { XMI_HDR(4), 0x90, 0x3c, 0x40, 0x81 };
static const uint8_t xmi_notelen_none[] = { XMI_HDR(3), 0x90, 0x3c, 0x40 };
static const uint8_t xmi_tempo_short[] = { XMI_HDR(3), 0xff, 0x51, 0x03 };
/* well-formed, GHSA-6232-3wmf-99qf: note 0xFF on channel 15 is masked */
static const uint8_t xmi_ok[] = { XMI_HDR(5), 0x9f, 0xff, 0x7f, 0x10, 0x00 };

/* GHSA-rw5v-rj65-2xrg: HMI track offset that wraps the bounds check */
static struct _mdi *parse_hmi_offset(uint32_t offset) {
    uint32_t size = 400;
    uint8_t *exact = calloc(1, size);
    struct _mdi *mdi;
    assert(exact != NULL);
    memcpy(exact, "HMI-MIDISONG061595", 18);
    exact[212] = 120; /* bpm */
    exact[228] = 1;   /* tracks */
    exact[370] = offset & 0xff;
    exact[371] = (offset >> 8) & 0xff;
    exact[372] = (offset >> 16) & 0xff;
    exact[373] = (offset >> 24) & 0xff;
    mdi = _WM_ParseNewHmi(exact, size);
    free(exact);
    return mdi;
}

/* minimal 776-byte HMP header with one chunk appended */
static struct _mdi *parse_hmp(const uint8_t *chunk, uint32_t len) {
    uint32_t size = 776 + len;
    uint8_t *exact = calloc(1, size);
    struct _mdi *mdi;
    assert(exact != NULL);
    memcpy(exact, "HMIMIDIP", 8);
    exact[48] = 1;    /* chunks */
    exact[56] = 120;  /* bpm */
    memcpy(exact + 776, chunk, len);
    mdi = _WM_ParseNewHmp(exact, size);
    free(exact);
    return mdi;
}

static struct _mdi *parse(struct _mdi *(*fn)(const uint8_t *, uint32_t),
                          const uint8_t *data, uint32_t len) {
    uint8_t *exact = malloc(len);
    struct _mdi *mdi;
    assert(exact != NULL);
    memcpy(exact, data, len);
    mdi = fn(exact, len);
    free(exact);
    return mdi;
}

int main(void) {
    struct _mdi *mdi;

    _WM_SampleRate = 32072;

    assert(parse(_WM_ParseNewMidi, midi_type0_vlq, sizeof(midi_type0_vlq)) == NULL);

    /* truncated MUS ends the song where the data ends, like the loop does */
    mdi = parse(_WM_ParseNewMus, mus_ofs0, sizeof(mus_ofs0));
    if (mdi) _WM_freeMDI(mdi);
    mdi = parse(_WM_ParseNewMus, mus_fastpath, sizeof(mus_fastpath));
    if (mdi) _WM_freeMDI(mdi);
    mdi = parse(_WM_ParseNewMus, mus_tick_vlq, sizeof(mus_tick_vlq));
    if (mdi) _WM_freeMDI(mdi);

    assert(parse_hmp(hmp_delta_eof, sizeof(hmp_delta_eof)) == NULL);
    assert(parse_hmp(hmp_event_eof, sizeof(hmp_event_eof)) == NULL);
    assert(parse_hmp(hmp_len_underflow, sizeof(hmp_len_underflow)) == NULL);
    mdi = parse_hmp(hmp_ok, sizeof(hmp_ok));
    assert(mdi != NULL);
    _WM_freeMDI(mdi);

    assert(parse_hmi_offset(0xffffffff) == NULL);
    assert(parse_hmi_offset(0xffffffa2) == NULL);

    assert(parse(_WM_ParseNewXmi, xmi_notelen_eof, sizeof(xmi_notelen_eof)) == NULL);
    assert(parse(_WM_ParseNewXmi, xmi_notelen_none, sizeof(xmi_notelen_none)) == NULL);
    assert(parse(_WM_ParseNewXmi, xmi_tempo_short, sizeof(xmi_tempo_short)) == NULL);
    mdi = parse(_WM_ParseNewXmi, xmi_ok, sizeof(xmi_ok));
    assert(mdi != NULL);
    _WM_freeMDI(mdi);

    assert(parse(_WM_ParseNewXmi, xmi_hdr_eof, sizeof(xmi_hdr_eof)) == NULL);
    assert(parse(_WM_ParseNewXmi, xmi_no_cat, sizeof(xmi_no_cat)) == NULL);

    mdi = parse(_WM_ParseNewMus, mus_ok, sizeof(mus_ok));
    assert(mdi != NULL);
    _WM_freeMDI(mdi);
    return 0;
}
