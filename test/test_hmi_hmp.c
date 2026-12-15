/* assert-based test for the HMI and HMP parsers and converters on hostile
 * input.
 *
 * Each input is in an exact-size heap buffer, so a read past the end is
 * caught by AddressSanitizer (build with -fsanitize=address).
 *
 * - an HMI 0xFE event, note length or delta cut off by the end of the file
 *   was read past it;
 * - 255 HMI track offsets aliasing one track multiplied the work;
 * - an HMI delta of 2^28 ticks or an HMP delta of 6 bytes made the
 *   converters shift out of range;
 * - an HMP chunk count of 0xFFFFFFFF sized huge arrays. */
#undef NDEBUG /* the asserts are the test; keep them in a Release build */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "wildmidi_lib.h"
#include "internal_midi.h"
#include "f_hmi.h"
#include "f_hmp.h"
#include "hmi2mid.h"
#include "hmp2mid.h"
#include "wm_error.h"

static const uint8_t hmi_fe_eof[] = { 0x00, 0xfe };
static const uint8_t hmi_fe10_eof[] = { 0x00, 0xfe, 0x10 };
static const uint8_t hmi_delta_eof[] = { 0x00, 0xc0, 0x05, 0x81 };
static const uint8_t hmi_notelen_eof[] = { 0x00, 0x90, 0x3c, 0x40, 0x81 };
static const uint8_t hmi_long_delta[] = {
    0x81, 0x80, 0x80, 0x80, 0x00, 0xff, 0x2f, 0x00
};
static const uint8_t hmi_ok[] = {
    0x00, 0x90, 0x3c, 0x40, 0x10, 0x00, 0xff, 0x2f, 0x00
};
/* HMP chunk: number, length, track, a 6 byte delta, End-of-Track */
static const uint8_t hmp_long_delta[] = {
    0,0,0,0, 22,0,0,0, 0,0,0,0, 0,0,0,0,0,0x80, 0xff,0x2f,0x00, 0x00
};

/* HMI file with ntracks track offsets, all pointing at one track */
static uint8_t *hmi(const uint8_t *track, uint32_t len, uint32_t ntracks,
                    uint32_t *size) {
    uint32_t ofs = 370 + 17 * ntracks;
    uint32_t i;
    uint8_t *buf;

    *size = ofs + 0x5e + len;
    buf = calloc(1, *size);
    assert(buf != NULL);
    memcpy(buf, "HMI-MIDISONG061595", 18);
    buf[212] = 120;     /* bpm */
    buf[228] = ntracks;
    for (i = 0; i < ntracks; i++) {
        buf[370 + 4 * i] = ofs & 0xff;
        buf[371 + 4 * i] = ofs >> 8;
    }
    memcpy(buf + ofs, "HMI-MIDITRACK", 13);
    buf[ofs + 0x57] = 0x5e; /* header length */
    memcpy(buf + ofs + 0x5e, track, len);
    return buf;
}

static int parse_hmi(const uint8_t *track, uint32_t len, uint32_t ntracks) {
    uint32_t size;
    uint8_t *buf = hmi(track, len, ntracks, &size);
    struct _mdi *mdi = _WM_ParseNewHmi(buf, size);

    free(buf);
    if (!mdi)
        return -1;
    _WM_freeMDI(mdi);
    return 0;
}

static int convert_hmi(const uint8_t *track, uint32_t len) {
    uint32_t size, midsize;
    uint8_t *buf = hmi(track, len, 1, &size);
    uint8_t *mid;
    int ret = _WM_hmi2midi(buf, size, &mid, &midsize);

    free(buf);
    free(mid);
    return ret;
}

/* 776 byte HMP header with nchunks chunks, followed by chunk */
static uint8_t *hmp(const uint8_t *chunk, uint32_t len, uint32_t nchunks) {
    uint8_t *buf = calloc(1, 776 + len);
    int i;

    assert(buf != NULL);
    memcpy(buf, "HMIMIDIP", 8);
    for (i = 0; i < 4; i++)
        buf[48 + i] = (nchunks >> (8 * i)) & 0xff;
    buf[56] = 120;  /* bpm */
    memcpy(buf + 776, chunk, len);
    return buf;
}

#define PARSE_HMI(a, n) parse_hmi((a), sizeof(a), (n))
#define CONVERT_HMI(a) convert_hmi((a), sizeof(a))

int main(void) {
    uint8_t alias[3 * 100 + 4];
    uint8_t *buf, *mid;
    uint32_t i, size;

    _WM_SampleRate = 32072;

    assert(PARSE_HMI(hmi_fe_eof, 1) == -1);
    assert(PARSE_HMI(hmi_fe10_eof, 1) == -1);
    assert(PARSE_HMI(hmi_delta_eof, 1) == -1);
    assert(PARSE_HMI(hmi_notelen_eof, 1) == -1);
    assert(PARSE_HMI(hmi_ok, 1) == 0);

    /* 100 program changes, one tick apart */
    alias[0] = 0x00;
    for (i = 0; i < 100; i++)
        memcpy(alias + 1 + 3 * i, "\xc0\x00\x01", 3);
    memcpy(alias + 1 + 3 * i, "\xff\x2f\x00", 3);
    assert(PARSE_HMI(alias, 1) == 0);
    assert(PARSE_HMI(alias, 255) == -1);

    assert(CONVERT_HMI(hmi_long_delta) == -1);
    assert(CONVERT_HMI(hmi_ok) == 0);

    buf = hmp(hmp_long_delta, sizeof(hmp_long_delta), 1);
    assert(_WM_hmp2midi(buf, 776 + sizeof(hmp_long_delta), &mid, &size) == -1);
    free(buf);

    buf = hmp(hmp_long_delta, sizeof(hmp_long_delta), 0xffffffff);
    assert(_WM_ParseNewHmp(buf, 776 + sizeof(hmp_long_delta)) == NULL);
    free(buf);

    free(_WM_Global_ErrorS);
    return 0;
}
