/* assert-based test for config parser and error formatting bounds.
 *
 * GHSA-wrc2-gjfj-7r54:
 * FZ-0062: an env_time/env_level token too short to hold its '=' and value,
 *   at the very end of a config, was indexed past the buffer.
 * FZ-0089: `dir ""` read the byte before the directory string.
 * FZ-0053: an error naming a long file was formatted past its 256-byte buffer.
 *
 * A config sourcing itself overflowed the stack, a source line without a
 * name leaked the directory, and a huge amp= overflowed a shift.
 *
 * Configs are served from exact-size buffers (plus the one spare byte the VIO
 * contract requires), so ASan (-fsanitize=address) catches an over-read. */
#undef NDEBUG /* the asserts are the test; keep them in a Release build */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "wildmidi_lib.h"
#include "wm_error.h"

static const char *config_text;

static void *buffer_config(const char *filename, uint32_t *size) {
    uint32_t len = (uint32_t)strlen(config_text);
    char *copy = malloc(len + 1);
    (void)filename;
    assert(copy != NULL);
    memcpy(copy, config_text, len);
    copy[len] = 0;
    *size = len;
    return copy;
}

static void free_config(void *p) {
    free(p);
}

static int init_with(const char *text) {
    struct _WM_VIO vio = { buffer_config, free_config };
    int res;
    config_text = text;
    res = WildMidi_InitVIO(&vio, "test.cfg", 44100, 0);
    if (res == 0) WildMidi_Shutdown();
    return res;
}

static void short_envelope_tokens_at_end_of_file(void) {
    init_with("dir /tmp/\nbank 0\n0 x.pat env_time1");
    init_with("dir /tmp/\nbank 0\n0 x.pat env_level1");
    init_with("dir /tmp/\nbank 0\n0 x.pat env_time1=");
    init_with("dir /tmp/\nbank 0\n0 x.pat env_level1=");
}

static void empty_dir_is_rejected(void) {
    assert(init_with("dir \"\"") == -1);
    assert(init_with("dir /tmp") == 0);
}

static void source_errors(void) {
    /* buffer_config() serves the same text for every file */
    assert(init_with("source test.cfg") == -1);
    assert(init_with("dir /tmp/\nsource") == -1);
}

static void huge_amp_is_ignored(void) {
    assert(init_with("dir /tmp/\nbank 0\n0 x.pat amp=99999999 note=200") == 0);
}

static void long_error_text_is_truncated(void) {
    char name[3001];
    memset(name, 'n', sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    /* the cause comes before the name, so truncating the name keeps it */
    _WM_GLOBAL_ERROR(WM_ERR_STAT, name, ENOENT);
    assert(strlen(_WM_Global_ErrorS) == 255);
    assert(strstr(_WM_Global_ErrorS, strerror(ENOENT)) != NULL);
    _WM_GLOBAL_ERROR(WM_ERR_CORUPT, name, 0);
    assert(strlen(_WM_Global_ErrorS) == 255);
    assert(strstr(_WM_Global_ErrorS, "File corrupt") != NULL);
    free(_WM_Global_ErrorS);
    _WM_Global_ErrorS = NULL;
    _WM_ERROR_NEW("%s", name);
    assert(strlen(_WM_Global_ErrorS) == 255);
    free(_WM_Global_ErrorS);
    _WM_Global_ErrorS = NULL;
}

int main(void) {
    short_envelope_tokens_at_end_of_file();
    empty_dir_is_rejected();
    source_errors();
    huge_amp_is_ignored();
    long_error_text_is_truncated();
    return 0;
}
