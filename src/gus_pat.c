/*
 * gus_pat.c -- Midi Wavetable Processing library
 *
 * Copyright (C) WildMIDI Developers 2001-2016
 *
 * This file is part of WildMIDI.
 *
 * WildMIDI is free software: you can redistribute and/or modify the player
 * under the terms of the GNU General Public License and you can redistribute
 * and/or modify the library under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation, either version 3 of
 * the licenses, or(at your option) any later version.
 *
 * WildMIDI is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License and
 * the GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License and the
 * GNU Lesser General Public License along with WildMIDI.  If not,  see
 * <http://www.gnu.org/licenses/>.
 */

#include "config.h"

#define __STDC_LIMIT_MACROS
#include <stdint.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gus_pat.h"
#include "common.h"
#include "wm_error.h"
#include "file_io.h"
#include "sample.h"

/* #define DEBUG_GUSPAT */
#ifdef DEBUG_GUSPAT
#define GUSPAT_FILENAME_DEBUG(dx) fprintf(stderr,"\r%s\n",dx)

#define GUSPAT_INT_DEBUG(dx,dy) fprintf(stderr,"\r%s: %i\n",dx,dy)
#define GUSPAT_FLOAT_DEBUG(dx,dy) fprintf(stderr,"\r%s: %f\n",dx,dy)
#define GUSPAT_START_DEBUG() fprintf(stderr,"\r")
#define GUSPAT_MODE_DEBUG(dx,dy,dz) if (dx & dy) fprintf(stderr,"%s",dz)
#define GUSPAT_END_DEBUG() fprintf(stderr,"\n")
#else
#define GUSPAT_FILENAME_DEBUG(dx)
#define GUSPAT_INT_DEBUG(dx,dy)
#define GUSPAT_FLOAT_DEBUG(dx,dy)
#define GUSPAT_START_DEBUG()
#define GUSPAT_MODE_DEBUG(dx,dy,dz)
#define GUSPAT_END_DEBUG()
#endif

/* Sample data conversion: every GUS sample mode ends up as signed 16-bit
 * frames, playing forward, with any ping-pong loop unrolled. */

/* A ping-pong loop ending on the last frame reads one frame past the data.
 * That frame decodes as zero bytes, which is what the file buffer's
 * terminating NUL gave the converters this replaced. */
static int16_t gus_frame(const uint8_t *data, uint32_t frames, uint32_t frame, uint8_t modes) {
    uint16_t v;
    if (frame >= frames) {
        v = 0;
    } else if (modes & SAMPLE_16BIT) {
        v = (uint16_t)(data[frame * 2] | (data[frame * 2 + 1] << 8));
    } else {
        v = (uint16_t)(data[frame] << 8);
    }
    if (modes & SAMPLE_UNSIGNED) v ^= 0x8000;
    return (int16_t)v;
}

/* Loop points are in frames of the forward-playing output. The loader must
 * already have checked loop_start <= loop_end <= frames and that the
 * unrolled length fits in 22.10 fixed point. */
static int convert_gus_sample(const uint8_t *data, uint32_t data_bytes, struct _sample *gus_sample, uint32_t frames) {
    uint8_t modes = gus_sample->modes;
    uint32_t loop_start = gus_sample->loop_start;
    uint32_t loop_end = gus_sample->loop_end;
    uint32_t loop_length, new_length, i, src;
    int16_t *out;

    loop_length = loop_end - loop_start;
    if (!(modes & SAMPLE_PINGPONG)) loop_length = 0;
    new_length = frames + 2 * loop_length;

    out = (int16_t *) calloc(new_length + 2, sizeof(int16_t));
    if (out == NULL) {
        _WM_GLOBAL_ERROR(WM_ERR_MEM, NULL, errno);
        return -1;
    }

    /* An unrolled loop that ends on the last frame also stores that frame in
     * the first padding slot, where the mixer interpolates at the loop end. */
    for (i = 0; i < new_length + ((loop_length && loop_end == frames) ? 1 : 0); i++) {
        if (loop_length == 0 || i <= loop_end) {
            src = i;
        } else if (i <= loop_end + loop_length) {
            src = loop_end - (i - loop_end);
        } else if (i <= loop_end + 2 * loop_length) {
            src = loop_start + (i - loop_end - loop_length);
        } else {
            src = i - 2 * loop_length;
        }
        if (modes & SAMPLE_REVERSE) src = frames - 1 - src;
        out[i] = gus_frame(data, frames, src, modes);
    }

    /* An odd trailing byte of a forward 16-bit sample is not a frame, but
     * the first padding slot has always held it as the low byte, with the
     * byte that follows the sample (still inside the file buffer, which
     * has one spare byte) as the high byte. A ping-pong loop reaching the
     * last frame already filled that slot above. */
    if ((modes & SAMPLE_16BIT) && (data_bytes & 1)
            && !(modes & SAMPLE_REVERSE) && (loop_length == 0 || loop_end < frames)) {
        uint16_t v = (uint16_t)(data[data_bytes - 1] | (data[data_bytes] << 8));
        if (modes & SAMPLE_UNSIGNED) v ^= 0x8000;
        out[new_length] = (int16_t)v;
    }

    if (loop_length) {
        loop_start = loop_end;
        loop_end += 2 * loop_length;
    }

    gus_sample->data = out;
    gus_sample->data_length = new_length;
    gus_sample->loop_start = loop_start;
    gus_sample->loop_end = loop_end;
    gus_sample->modes &= ~(SAMPLE_UNSIGNED | SAMPLE_PINGPONG | SAMPLE_REVERSE);
    return 0;
}

static void free_gus_samples(struct _sample *s) {
    while (s) {
        struct _sample *next = s->next;
        free(s->data);
        free(s);
        s = next;
    }
}

/* sample loading */

struct _sample * _WM_load_gus_pat(const char *filename, int fix_release) {
    uint8_t *gus_patch;
    uint32_t gus_size;
    uint32_t gus_ptr;
    uint8_t no_of_samples;
    uint8_t envsusreltime, envreltime;
    struct _sample *gus_sample = NULL;
    struct _sample *first_gus_sample = NULL;
    uint32_t i = 0;

    uint32_t tmp_loop;

    WMIDI_UNUSED(fix_release);

    SAMPLE_CONVERT_DEBUG(_WM_FUNCTION); SAMPLE_CONVERT_DEBUG(filename);

    if ((gus_patch = (uint8_t *) _WM_BufferFile(filename, &gus_size)) == NULL) {
        return NULL;
    }
    if (gus_size < 239) {
        _WM_GLOBAL_ERROR(WM_ERR_CORUPT, filename, 0);
        _WM_FreeBufferFile(gus_patch);
        return NULL;
    }
    if (memcmp(gus_patch, "GF1PATCH110\0ID#000002", 22)
            && memcmp(gus_patch, "GF1PATCH100\0ID#000002", 22)) {
        _WM_GLOBAL_ERROR(WM_ERR_INVALID, filename, 0);
        _WM_FreeBufferFile(gus_patch);
        return NULL;
    }
    if (gus_patch[82] > 1) {
        _WM_GLOBAL_ERROR(WM_ERR_INVALID, filename, 0);
        _WM_FreeBufferFile(gus_patch);
        return NULL;
    }
    if (gus_patch[151] > 1) {
        _WM_GLOBAL_ERROR(WM_ERR_INVALID, filename, 0);
        _WM_FreeBufferFile(gus_patch);
        return NULL;
    }

    GUSPAT_FILENAME_DEBUG(filename);
    GUSPAT_INT_DEBUG("voices",gus_patch[83]);

    no_of_samples = gus_patch[198];
    gus_ptr = 239;
    while (no_of_samples) {
        uint32_t data_bytes, frames, unrolled_frames;
        uint64_t inc_div;
        struct _sample *new_sample = (struct _sample *) calloc(1, sizeof(struct _sample));
        if (new_sample == NULL) {
            _WM_GLOBAL_ERROR(WM_ERR_MEM, NULL, errno);
            goto fail;
        }
        if (first_gus_sample == NULL) {
            first_gus_sample = new_sample;
        } else {
            gus_sample->next = new_sample;
        }
        gus_sample = new_sample;

        /* GHSA-c2fg-6v3f-77wq: guard the 96-byte sample header read below.
         * no_of_samples (file byte 198) is untrusted, so gus_ptr may already
         * be past the buffer on any iteration. */
        if (gus_ptr > gus_size || gus_size - gus_ptr < 96) {
            goto corrupt;
        }

        gus_sample->loop_fraction = gus_patch[gus_ptr + 7];
        gus_sample->data_length = ((uint32_t)gus_patch[gus_ptr + 11] << 24)
                                | (gus_patch[gus_ptr + 10] << 16)
                                | (gus_patch[gus_ptr + 9]  <<  8)
                                |  gus_patch[gus_ptr + 8];
        gus_sample->loop_start  = ((uint32_t)gus_patch[gus_ptr + 15] << 24)
                                | (gus_patch[gus_ptr + 14] << 16)
                                | (gus_patch[gus_ptr + 13] <<  8)
                                |  gus_patch[gus_ptr + 12];
        gus_sample->loop_end    = ((uint32_t)gus_patch[gus_ptr + 19] << 24)
                                | (gus_patch[gus_ptr + 18] << 16)
                                | (gus_patch[gus_ptr + 17] <<  8)
                                |  gus_patch[gus_ptr + 16];
        gus_sample->rate        = (gus_patch[gus_ptr + 21] << 8)
                                |  gus_patch[gus_ptr + 20];
        gus_sample->freq_low    = ((uint32_t)gus_patch[gus_ptr + 25] << 24)
                                | (gus_patch[gus_ptr + 24] << 16)
                                | (gus_patch[gus_ptr + 23] <<  8)
                                |  gus_patch[gus_ptr + 22];
        gus_sample->freq_high   = ((uint32_t)gus_patch[gus_ptr + 29] << 24)
                                | (gus_patch[gus_ptr + 28] << 16)
                                | (gus_patch[gus_ptr + 27] <<  8)
                                |  gus_patch[gus_ptr + 26];
        gus_sample->freq_root   = ((uint32_t)gus_patch[gus_ptr + 33] << 24)
                                | (gus_patch[gus_ptr + 32] << 16)
                                | (gus_patch[gus_ptr + 31] <<  8)
                                |  gus_patch[gus_ptr + 30];

        if (gus_sample->rate == 0) {
            goto corrupt;
        }
        /* (freq_root * 512 / rate) * 2 rather than freq_root * 1024 / rate keeps
         * the rounding every existing patch was tuned with. */
        inc_div = (((uint64_t)gus_sample->freq_root * 512) / gus_sample->rate) * 2;
        if (inc_div == 0 || inc_div > (uint64_t)UINT32_MAX) {
            goto corrupt;
        }
        gus_sample->inc_div = (uint32_t)inc_div;

#if 0
        /* We dont use this info at this time, kept in here for info */
        printf("\rTremolo Sweep: %i, Rate: %i, Depth %i\n",
                gus_patch[gus_ptr+49], gus_patch[gus_ptr+50], gus_patch[gus_ptr+51]);
        printf("\rVibrato Sweep: %i, Rate: %i, Depth %i\n",
                gus_patch[gus_ptr+52], gus_patch[gus_ptr+53], gus_patch[gus_ptr+54]);
#endif
        gus_sample->modes = gus_patch[gus_ptr + 55];
        gus_sample->scale_frequency = gus_patch[gus_ptr + 56]
                                    | (gus_patch[gus_ptr + 57] << 8);
        gus_sample->scale_factor    = gus_patch[gus_ptr + 58]
                                    | (gus_patch[gus_ptr + 59] << 8);
        /* ponytail: some pre-1.10 patches leave both zero; treat as identity. */
        if (gus_sample->scale_factor == 0 && gus_sample->scale_frequency == 0) {
            gus_sample->scale_frequency = 60;
            gus_sample->scale_factor = 1024;
        }
        GUSPAT_START_DEBUG(); GUSPAT_MODE_DEBUG(gus_patch[gus_ptr+55], SAMPLE_16BIT, "16bit "); GUSPAT_MODE_DEBUG(gus_patch[gus_ptr+55], SAMPLE_UNSIGNED, "Unsigned "); GUSPAT_MODE_DEBUG(gus_patch[gus_ptr+55], SAMPLE_LOOP, "Loop "); GUSPAT_MODE_DEBUG(gus_patch[gus_ptr+55], SAMPLE_PINGPONG, "PingPong "); GUSPAT_MODE_DEBUG(gus_patch[gus_ptr+55], SAMPLE_REVERSE, "Reverse "); GUSPAT_MODE_DEBUG(gus_patch[gus_ptr+55], SAMPLE_SUSTAIN, "Sustain "); GUSPAT_MODE_DEBUG(gus_patch[gus_ptr+55], SAMPLE_ENVELOPE, "Envelope "); GUSPAT_MODE_DEBUG(gus_patch[gus_ptr+55], SAMPLE_CLAMPED, "Clamped "); GUSPAT_END_DEBUG();

        if (gus_sample->loop_start > gus_sample->loop_end) {
            tmp_loop = gus_sample->loop_end;
            gus_sample->loop_end = gus_sample->loop_start;
            gus_sample->loop_start = tmp_loop;
            gus_sample->loop_fraction =
                    ((gus_sample->loop_fraction & 0x0f) << 4)
                            | ((gus_sample->loop_fraction & 0xf0) >> 4);
        }

        /* GHSA-g5cc-5xv7-5f32: the header-range guard above ensures
         * gus_ptr + 96 <= gus_size. */
        data_bytes = gus_sample->data_length;
        if (data_bytes == 0
            || data_bytes > gus_size - gus_ptr - 96
            || gus_sample->loop_end > data_bytes) {
            goto corrupt;
        }

        /* Mirror the loop for a reversed sample while the points still
         * count bytes, so odd 16-bit points round as they always have. */
        if (gus_sample->modes & SAMPLE_REVERSE) {
            tmp_loop = gus_sample->loop_end;
            gus_sample->loop_end = data_bytes - gus_sample->loop_start;
            gus_sample->loop_start = data_bytes - tmp_loop;
            gus_sample->loop_fraction = ((gus_sample->loop_fraction & 0x0f) << 4)
                    | ((gus_sample->loop_fraction & 0xf0) >> 4);
        }

        /* From here on lengths and loop points count frames of the
         * forward-playing output, not bytes. A trailing odd byte of a 16-bit
         * sample is dropped. */
        if (gus_sample->modes & SAMPLE_16BIT) {
            frames = data_bytes >> 1;
            gus_sample->loop_start >>= 1;
            gus_sample->loop_end >>= 1;
        } else {
            frames = data_bytes;
        }
        if (gus_sample->loop_start == gus_sample->loop_end) {
            gus_sample->modes &= ~SAMPLE_PINGPONG;
        }
        unrolled_frames = frames;
        if (gus_sample->modes & SAMPLE_PINGPONG) {
            uint64_t n = (uint64_t)frames + 2 * (uint64_t)(gus_sample->loop_end - gus_sample->loop_start);
            unrolled_frames = (n > (uint64_t)UINT32_MAX) ? UINT32_MAX : (uint32_t)n;
        }
        /* data_length and the loop points are stored as 22.10 fixed point. */
        if (unrolled_frames > (UINT32_MAX >> 10)) {
            goto corrupt;
        }

        /* All sorts of annoying things happen with pat files.
           One of them is that the sustained release time and
           normal release time gets mixed up because software got muddled */
        envsusreltime = env_time_table[gus_patch[gus_ptr + 40]];
        envreltime = env_time_table[gus_patch[gus_ptr + 41]];
        if (envsusreltime < envreltime) {
            /* EXPERIMENTAL */
            gus_patch[gus_ptr + 40] = gus_patch[gus_ptr + 41];
            /* timidity does this: */
            gus_patch[gus_ptr + 41] = 0x3f;
            gus_patch[gus_ptr + 42] = 0x3f;

            gus_patch[gus_ptr + 46] = gus_patch[gus_ptr + 47];
            gus_patch[gus_ptr + 47] = 0;
            gus_patch[gus_ptr + 48] = 0;
        }

        /* lets set up the envelope data */
        for (i = 0; i < 6; i++) {
            GUSPAT_INT_DEBUG("Envelope #",i);
            if (gus_sample->modes & SAMPLE_ENVELOPE) {
                uint8_t env_rate = gus_patch[gus_ptr + 37 + i];
                gus_sample->env_target[i] = 16448 * gus_patch[gus_ptr + 43 + i];
                GUSPAT_INT_DEBUG("Envelope Level",gus_patch[gus_ptr+43+i]); GUSPAT_FLOAT_DEBUG("Envelope Time",env_time_table[env_rate]);
                /* Rate bytes 0, 64, 128 and 192 have a time of 0.0: dividing by it
                 * gives inf, and casting that to int32_t is undefined (INT_MIN on
                 * x86, a negative rate), so the fallback below never ran. */
                if (env_time_table[env_rate] == 0.0f) {
                    gus_sample->env_rate[i] = 0;
                } else {
                    gus_sample->env_rate[i] = (int32_t) (4194303.0f
                            / ((float) _WM_SampleRate * env_time_table[env_rate]));
                }
                GUSPAT_INT_DEBUG("Envelope Rate",gus_sample->env_rate[i]); GUSPAT_INT_DEBUG("GUSPAT Rate",env_rate);
                if (gus_sample->env_rate[i] == 0) {
                    _WM_DEBUG_MSG("%s: Warning: found invalid envelope(%u) rate setting in %s. Using %f instead.",
                                  _WM_FUNCTION, i, filename, env_time_table[63]);
                    gus_sample->env_rate[i] = (int32_t) (4194303.0f
                            / ((float) _WM_SampleRate * env_time_table[63]));
                    GUSPAT_FLOAT_DEBUG("Envelope Time",env_time_table[63]);
                }
            } else {
                gus_sample->env_target[i] = 4194303;
                gus_sample->env_rate[i] = (int32_t) (4194303.0f
                        / ((float) _WM_SampleRate * env_time_table[63]));
                GUSPAT_FLOAT_DEBUG("Envelope Time",env_time_table[63]);
            }
        }

        gus_sample->env_target[6] = 0;
        gus_sample->env_rate[6] = (int32_t) (4194303.0f
                / ((float) _WM_SampleRate * env_time_table[63]));

        gus_ptr += 96;

        if (convert_gus_sample(&gus_patch[gus_ptr], data_bytes, gus_sample, frames) == -1) {
            goto fail;
        }

        /*
         Test and set decay expected decay time after a note off
         NOTE: This sets samples for full range decay
         */
        if (gus_sample->modes & SAMPLE_ENVELOPE) {
            float samples_f = 0;

            if (gus_sample->modes & SAMPLE_CLAMPED) {
                samples_f = (4194301.0f - (float)gus_sample->env_target[5]) / gus_sample->env_rate[5];
            } else {
                if (gus_sample->modes & SAMPLE_SUSTAIN) {
                    samples_f = (4194301.0f - (float)gus_sample->env_target[3]) / gus_sample->env_rate[3];
                    samples_f += (float)(gus_sample->env_target[3] - gus_sample->env_target[4]) / gus_sample->env_rate[4];
                } else {
                    samples_f = (4194301.0f - (float)gus_sample->env_target[4]) / gus_sample->env_rate[4];
                }
                samples_f += (float)(gus_sample->env_target[4] - gus_sample->env_target[5]) / gus_sample->env_rate[5];
            }
            samples_f += (float)gus_sample->env_target[5] / gus_sample->env_rate[6];

            gus_sample->note_off_decay = (samples_f > 0) ? (uint32_t)samples_f : 0;

        } else {
            uint64_t decay = (uint64_t)gus_sample->data_length * _WM_SampleRate / gus_sample->rate;
            gus_sample->note_off_decay = (decay > (uint64_t)UINT32_MAX) ? UINT32_MAX : (uint32_t)decay;
        }

        gus_ptr += data_bytes;
        gus_sample->loop_start = (gus_sample->loop_start << 10)
                | (((gus_sample->loop_fraction & 0x0f) << 10) / 16);
        gus_sample->loop_end = (gus_sample->loop_end << 10)
                | (((gus_sample->loop_fraction & 0xf0) << 6) / 16);
        /* a fraction on a loop ending at the last frame points past it */
        if (gus_sample->loop_end > (gus_sample->data_length << 10)) {
            gus_sample->loop_end = gus_sample->data_length << 10;
        }
        if ((gus_sample->modes & SAMPLE_LOOP)
                && gus_sample->loop_end <= gus_sample->loop_start) {
            /* The mixer wraps with % loop_size: an empty or inverted loop
             * would divide by zero or never wrap at all. */
            gus_sample->modes &= ~SAMPLE_LOOP;
            gus_sample->loop_end = gus_sample->loop_start;
        }
        gus_sample->loop_size = gus_sample->loop_end - gus_sample->loop_start;
        gus_sample->data_length = gus_sample->data_length << 10;
        no_of_samples--;
    }
    _WM_FreeBufferFile(gus_patch);
    return first_gus_sample;

corrupt:
    _WM_GLOBAL_ERROR(WM_ERR_CORUPT, filename, 0);
fail:
    free_gus_samples(first_gus_sample);
    _WM_FreeBufferFile(gus_patch);
    return NULL;
}
