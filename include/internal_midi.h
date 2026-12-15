/*
 * internal_midi.h -- Midi Wavetable Processing library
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

#ifndef __INTERNAL_MIDI_H
#define __INTERNAL_MIDI_H

/*
 * Vibrato LFO (CC1 modulation wheel).
 *
 * GUS patches carry no usable LFO rate, so - like TiMidity++ does when an
 * instrument has no intrinsic vibrato - we run a fixed 5Hz triangle LFO and
 * scale its depth by the wheel position. Depth at full wheel defaults to
 * 50 cents, matching the SF2.01 s8.4.4 default CC1->vibLfoToPitch modulator
 * that FluidSynth installs, and is settable via RPN 5.
 *
 * The LFO is updated once per VIB_BLOCK output samples rather than per sample:
 * at 5Hz a 64 sample block is ~1.5ms of phase error at 44.1kHz, inaudible,
 * and it keeps the mixer inner loop cheap on slow targets (DOS, Amiga).
 */
#define VIB_RATE_HZ      5
#define VIB_BLOCK        64
#define VIB_PHASE_BITS   16
#define VIB_PHASE_MASK   0xFFFF
#define VIB_DEPTH_DEFAULT 50   /* cents at full wheel */
#define VIB_DEPTH_MAX    600   /* clamp, same ceiling as TiMidity++ */

struct _channel {
    uint8_t bank;
    struct _patch *patch;
    uint8_t hold;
    uint8_t volume;
    uint8_t pressure;
    uint8_t expression;
    int8_t  balance;
    int8_t  pan;
    int16_t left_adjust;
    int16_t right_adjust;
    int16_t pitch;
    int16_t pitch_range;
    int32_t pitch_adjust;
    uint16_t reg_data;
    uint8_t reg_non;
    uint8_t isdrum;
    uint8_t modulation;      /* CC1 modulation wheel, 0-127 */
    int16_t mod_depth_range; /* RPN 5, vibrato depth at full wheel, in cents */
};

struct _event_data {
    uint8_t channel;
    union Data {
        uint32_t value;
        char * string;
    } data;
};

struct _note {
    uint16_t noteid;
    uint8_t velocity;
    struct _patch *patch;
    struct _sample *sample;
    uint32_t sample_pos;
    uint32_t sample_inc;
    int32_t env_inc;
    uint8_t env;
    int32_t env_level;
    uint8_t modes;
    uint8_t hold;
    uint8_t active;
    struct _note *replay;
    struct _note *next;
    uint32_t left_mix_volume;
    uint32_t right_mix_volume;
    uint8_t is_off;
    uint8_t ignore_chan_events;
    /* Vibrato LFO. When vib_depth is zero the mixers skip all LFO work and
       sample_inc stays the plain unmodulated increment. */
    int32_t vib_depth;    /* pitch swing at full LFO travel, in cents */
    uint16_t vib_phase;   /* 0..VIB_PHASE_MASK, wraps freely */
    uint16_t vib_inc;     /* phase advance per LFO update block */
};

struct _mdi;

enum _event_type {
    ev_null = -1,
    ev_midi_divisions,
    ev_note_off,
    ev_note_on,
    ev_aftertouch,
    ev_control_bank_select,
    ev_control_channel_modulation,
    ev_control_data_entry_course,
    ev_control_channel_volume,
    ev_control_channel_balance,
    ev_control_channel_pan,
    ev_control_channel_expression,
    ev_control_data_entry_fine,
    ev_control_channel_hold,
    ev_control_data_increment,
    ev_control_data_decrement,
    ev_control_non_registered_param_fine,
    ev_control_non_registered_param_course,
    ev_control_registered_param_fine,
    ev_control_registered_param_course,
    ev_control_channel_sound_off,
    ev_control_channel_controllers_off,
    ev_control_channel_notes_off,
    ev_control_dummy,
    ev_patch,
    ev_channel_pressure,
    ev_pitch,
    ev_sysex_roland_drum_track,
    ev_sysex_gm_reset,
    ev_sysex_roland_reset,
    ev_sysex_yamaha_reset,
    ev_meta_endoftrack,
    ev_meta_tempo,
    ev_meta_timesignature,
    ev_meta_keysignature,
    ev_meta_sequenceno,
    ev_meta_channelprefix,
    ev_meta_portprefix,
    ev_meta_smpteoffset,
    ev_meta_text,
    ev_meta_copyright,
    ev_meta_trackname,
    ev_meta_instrumentname,
    ev_meta_lyric,
    ev_meta_marker,
    ev_meta_cuepoint
};

struct _event {
    enum _event_type evtype;
    void (*do_event)(struct _mdi *mdi, struct _event_data *data);
    struct _event_data event_data;
    uint32_t samples_to_next;
    uint32_t samples_to_next_fixed;
};

struct _mdi {
    int lock;
    uint32_t samples_to_mix;
    struct _event *events;
    struct _event *current_event;
    uint32_t event_count;
    uint32_t events_size; /* try to stay optimally ahead to prevent reallocs */
    struct _WM_Info extra_info;
    size_t copyright_len; /* strlen(extra_info.copyright) */
    struct _WM_Info *tmp_info;
    uint16_t midi_master_vol;
    struct _channel channel[16];
    struct _note *note;
    struct _note note_table[2][16][128];

    struct _patch **patches;
    uint32_t patch_count;
    int16_t amp;

    int32_t *mix_buffer;
    uint32_t mix_buffer_size;

    struct _rvb *reverb;

    int32_t dyn_vol_peak;
    double dyn_vol_adjust;
    double dyn_vol;
    double dyn_vol_to_reach;

    uint8_t is_type2;

    /* counts output samples toward the next vibrato LFO update; kept on the
       mdi so LFO phase stays continuous across output buffer boundaries */
    uint32_t vib_block_count;

    char *lyric;

    void *sf2_synth; /* per-mdi TinySoundFont instance, NULL unless a soundfont is loaded */
    void *mafm_synth; /* per-mdi Yamaha FM instance, NULL unless a SMAF file carries custom voices */
};


extern int16_t _WM_lin_volume[];
extern uint32_t _WM_freq_table[];

/* ===================== */

/*
 * All "do" functions need to be "extern" for playback
 */
extern void _WM_do_midi_divisions(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_note_off(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_note_on(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_aftertouch(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_bank_select(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_channel_modulation(struct _mdi *mdi, struct _event_data *data);
/* Advances a note's vibrato LFO one VIB_BLOCK and updates its sample_inc.
   Only call when nte->vib_depth is non-zero. */
extern void _WM_update_note_vibrato(struct _mdi *mdi, struct _note *nte);
/* As above but without advancing the LFO, for re-applying a pitch bend at the
   current phase. Only call when nte->vib_depth is non-zero. */
extern void _WM_update_note_vibrato_at_phase(struct _mdi *mdi, struct _note *nte);
extern void _WM_do_control_data_entry_course(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_channel_volume(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_channel_balance(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_channel_pan(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_channel_expression(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_data_entry_fine(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_channel_hold(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_data_increment(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_data_decrement(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_non_registered_param_fine(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_non_registered_param_course(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_registered_param_fine(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_registered_param_course(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_channel_sound_off(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_channel_controllers_off(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_channel_notes_off(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_control_dummy(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_patch(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_channel_pressure(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_pitch(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_sysex_roland_drum_track(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_sysex_gm_reset(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_sysex_roland_reset(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_sysex_yamaha_reset(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_endoftrack(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_tempo(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_timesignature(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_keysignature(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_sequenceno(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_channelprefix(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_portprefix(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_smpteoffset(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_text(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_copyright(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_trackname(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_instrumentname(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_lyric(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_marker(struct _mdi *mdi, struct _event_data *data);
extern void _WM_do_meta_cuepoint(struct _mdi *mdi, struct _event_data *data);

/*
 * We need to expose these functions for use on some or the parsers due to some
 * formats not being able to trigger these events via _WM_Setup_Midi_Event.
 */
extern int _WM_midi_setup_noteoff(struct _mdi *mdi, uint8_t channel, uint8_t note, uint8_t velocity);
extern int _WM_midi_setup_endoftrack(struct _mdi *mdi);
extern int _WM_midi_setup_tempo(struct _mdi *mdi, uint32_t setting);

/* ===================== */

/*
 * Only non-standard midi event or non-track event setup functions need to be here
 */
extern int _WM_midi_setup_divisions(struct _mdi *mdi, uint32_t divisions);

/* ===================== */

/*
 * All other declarations
 */

extern struct _mdi * _WM_initMDI(void);
extern void _WM_freeMDI(struct _mdi *mdi);
extern uint32_t _WM_SetupMidiEvent(struct _mdi *mdi, const uint8_t *event_data, uint32_t inlen, uint8_t running_event);
extern void _WM_ResetToStart(struct _mdi *mdi);
extern void _WM_do_pan_adjust(struct _mdi *mdi, uint8_t ch);
extern void _WM_do_note_off_extra(struct _note *nte);
/* extern void _WM_DynamicVolumeAdjust(struct _mdi *mdi, int32_t *tmp_buffer, uint32_t buffer_used);*/
extern void _WM_AdjustChannelVolumes(struct _mdi *mdi, uint8_t ch);
extern float _WM_GetSamplesPerTick(uint32_t divisions, uint32_t tempo);
extern int _WM_AddDelayToLastEvent(struct _mdi *mdi, float sample_count_f,
                                   float *sample_remainder);

#endif /* __INTERNAL_MIDI_H */

