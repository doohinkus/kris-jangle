/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* Kris Jangle: the FM-1 plays the start of a public-domain carol (SONG:
 * on the HOME screen, turn SELECT) and you replay it on the keys. The
 * song builds as you level up: level 1 asks for the first 3 notes, and
 * each level adds 3 more on top of all the notes before, so the last
 * level (11) is the whole 32-note song on piano (or the selected sound)
 * throughout. Three misses sends you to Grump Mode (a recorded jeer,
 * then a retry). Finishing the whole song
 * brings up a celebration screen offering the next song.
 * Part of the unity build (device/unity.c, host/plat_host.c), after the
 * platform: gfx.c and announce.c are in scope. */
#include "fastmath.h"
#include "sprite_data.h"
#include "chord_data.h"
#include "qr_data.h"
#include "bed_data.h"
#include "song_data.h"
#include "arrangement_data.h"

#ifdef PLAT_HOST
#include <stdio.h>                       /* the arrangement trace (FM1B_ARR_TRACE) */
#include <stdlib.h>                      /* getenv */
#endif

#define SET_MAGIC 0x43435238u            /* "CCR8": 4-carol settings, the knobs, and K4's speed word */
#define SET_MAGIC_V7 0x43435237u         /* "CCR7": before K4 (upgraded below) */
#define SET_MAGIC_V6 0x43435236u         /* "CCR6": the 1..10 knobs (upgraded below) */
#define SET_MAGIC_V5 0x43435235u         /* "CCR5": before the knobs (upgraded below) */
#define SET_MAGIC_V4 0x43435234u         /* "CCR4": pre-staff 4-carol record (upgraded below) */
#define SC_KNOB_MAX 10u                  /* Santa Clause knobs: 0 (no effect) .. 10 */
#define SET_MAGIC_V3 0x43435233u           /* "CCR3": 3-carol record (pre-O Christmas Tree) */
#define SET_MAGIC_OLD 0x43435232u        /* "CCR2": pre-sound settings record */
#define NVOICES 16           /* a carol's dozen held notes, their release tails, and the demo's own */
#define NCAROLS 4
#define NPHRASES 8
#define PHRASE_LEN 4
#define NSONG_NOTES (NPHRASES * PHRASE_LEN)   /* 32 notes per carol, flattened */
#define NOTES_PER_LEVEL 3
#define NLEVELS 11                       /* 3,6,...,30,32 notes: level 11 is the whole song */
#define NWORDS 64              /* legacy: Carol Codes were removed; kept for the old record load */

/* The play mode (GLO cycles it): EASY = LISTEN blink + a steady mid-level key to
 * press in PLAY; MEDIUM = LISTEN blink only (the original behaviour); HARD =
 * no LED guidance at all. Stored in the settings' spare bytes so old saves
 * (scores, codes) keep working with no magic bump. The default is MEDIUM
 * (settings_defaults); a save that already holds a mode keeps it. */
enum { MODE_EASY = 0, MODE_MEDIUM, MODE_HARD, NMODES };
static const char *const MODE_NAME[NMODES] = {"EASY", "MEDIUM", "HARD"};
/* Demo speed: the dead grain byte holds it; fresh saves start at 1.5x. */
enum { TEMPO_1X, TEMPO_125, TEMPO_15, NTEMPO };
static const char *const TEMPO_NAME[NTEMPO] = {"1x", "1.25x", "1.5x"};

typedef struct {
    uint32_t magic;
    uint32_t best_score[NCAROLS];
    uint16_t best_level[NCAROLS];
    uint8_t last_w1, last_w2;            /* dead: Pass It On was removed; kept for record size */
    uint8_t sound_on, leds_on;           /* leds_on: kept for the store layout; superseded by mode */
    uint8_t rsv[2];                      /* rsv[0] = the play mode (MODE_*); rsv[1] = the MIDI mode (MIDI_*) */
    uint8_t snd;                         /* selected sound (SND_*) */
    uint8_t env_a, env_d, env_r;         /* dead: envelope was removed; kept for record size */
    uint8_t grain;                       /* dead: grain was removed; kept for record size */
    uint8_t staff;                       /* the grown-ups' staff on the game screens: 0 = off, 1 = on */
    uint8_t knob_hi[3];                  /* Santa Clause knobs: high byte of each 16-bit, 4-carol word */
    uint8_t spd[2];                      /* K4's tape speed: one 16-bit word, a nibble per carol = level + 5 */
} settings_t;
/* The pre-K4 record (CCR7): today's shape without the speed word. The CCR6
 * record is this shape too, with its knobs still in the 1..10 nibbles. */
typedef struct {
    uint32_t magic;
    uint32_t best_score[NCAROLS];
    uint16_t best_level[NCAROLS];
    uint8_t last_w1, last_w2;
    uint8_t sound_on, leds_on;
    uint8_t rsv[2];
    uint8_t snd;
    uint8_t env_a, env_d, env_r;
    uint8_t grain;
    uint8_t staff;
    uint8_t knob_hi[3];
} settings_v7_t;
/* The pre-knob record (CCR5): same shape, without the three high bytes. */
typedef struct {
    uint32_t magic;
    uint32_t best_score[NCAROLS];
    uint16_t best_level[NCAROLS];
    uint8_t last_w1, last_w2;
    uint8_t sound_on, leds_on;
    uint8_t rsv[2];
    uint8_t snd;
    uint8_t env_a, env_d, env_r;
    uint8_t grain;
    uint8_t staff;
} settings_v5_t;
/* The pre-staff record (CCR4, a byte shorter) loads through this and is upgraded. */
typedef struct {
    uint32_t magic;
    uint32_t best_score[NCAROLS];
    uint16_t best_level[NCAROLS];
    uint8_t last_w1, last_w2;
    uint8_t sound_on, leds_on;
    uint8_t rsv[2];
    uint8_t snd;
    uint8_t env_a, env_d, env_r;
    uint8_t grain;
} settings_v4_t;
/* The pre-sound record (CCR2, 28 bytes) loads through this and is upgraded.
 * The 3-carol CCR3 record (with sound/envelope/grain) loads through the
 * 3-wide v3 record below; both keep [3] so the current [NCAROLS] widening
 * does not change what an old save looks like. */
typedef struct {
    uint32_t magic;
    uint32_t best_score[3];
    uint16_t best_level[3];
    uint8_t last_w1, last_w2;
    uint8_t sound_on, leds_on;
    uint8_t rsv[2];
    uint8_t snd;
    uint8_t env_a, env_d, env_r;
    uint8_t grain;
} settings_v3_t;
typedef struct {
    uint32_t magic;
    uint32_t best_score[3];
    uint16_t best_level[3];
    uint8_t last_w1, last_w2;
    uint8_t sound_on, leds_on;
    uint8_t rsv[2];
} settings_legacy_t;
static settings_t set;
static uint8_t set_dirty;

static uint8_t play_mode(void) { return set.rsv[0]; }

/* Santa Clause's knobs are levels 0..10 (0 = no effect), stored as themselves
 * in four-bit nibbles: one 16-bit word per knob, four carols to a word. The
 * low byte reuses the dead envelope bytes so a CCR5 save converts in place. */
static uint16_t sc_knob_word(uint8_t k)
{
    uint8_t lo = k == 0u ? set.env_a : k == 1u ? set.env_d : set.env_r;
    return (uint16_t)((uint16_t)set.knob_hi[k] << 8 | lo);
}
static uint8_t sc_knob_nibble(uint8_t k, uint8_t rec)
{
    return (uint8_t)((sc_knob_word(k) >> ((rec & 3u) * 4u)) & 0xFu);
}
static uint8_t sc_knob_get(uint8_t rec, uint8_t k)
{
    uint8_t v = sc_knob_nibble(k, rec);
    return v <= SC_KNOB_MAX ? v : SC_KNOB_MAX;
}
static void sc_knob_set(uint8_t rec, uint8_t k, uint8_t level)
{
    uint32_t shift = (uint32_t)(rec & 3u) * 4u;
    uint8_t v = (uint8_t)(level > SC_KNOB_MAX ? SC_KNOB_MAX : level);
    uint16_t w = (uint16_t)((sc_knob_word(k) & ~(0xFu << shift)) | ((uint16_t)v << shift));
    if (k == 0u) set.env_a = (uint8_t)w;
    else if (k == 1u) set.env_d = (uint8_t)w;
    else set.env_r = (uint8_t)w;
    set.knob_hi[k] = (uint8_t)(w >> 8);
}
static void sc_knob_turn(uint8_t rec, uint8_t k, int32_t delta)
{
    int32_t v = (int32_t)sc_knob_get(rec, k) + delta;
    sc_knob_set(rec, k, (uint8_t)(v < 0 ? 0 : v > (int32_t)SC_KNOB_MAX ? (int32_t)SC_KNOB_MAX : v));
    set_dirty = 1;
}
/* Every stored knob nibble must be a level at most 10; otherwise the record
 * is from a shape we don't know and the ordinary upgrade/default path takes over. */
static int sc_knobs_valid(void)
{
    uint8_t k, r;
    for (k = 0; k < 3u; k++)
        for (r = 0; r < NCAROLS; r++)
            if (sc_knob_nibble(k, r) > SC_KNOB_MAX) return 0;
    return 1;
}
/* CCR5 and older kept the knobs as two bits each; spread them over 0..10. */
static void sc_knobs_upgrade_2bit(void)
{
    static const uint8_t MAP[4] = {0u, 3u, 7u, 10u};
    uint8_t k, r, b;
    for (k = 0; k < 3u; k++) {
        b = k == 0u ? set.env_a : k == 1u ? set.env_d : set.env_r;
        set.knob_hi[k] = 0u;
        for (r = 0; r < NCAROLS; r++)
            sc_knob_set(r, k, MAP[b >> (r * 2u) & 3u]);
    }
}

/* K4 is the tape speed, kept apart from the 0..10 knobs because its scale
 * runs through zero into reverse: the level is -5 (backwards at 1x) through
 * 5 (normal) to 10 (forwards at 2x), stored as level + 5 in a nibble — every
 * nibble 0..15 is a legal level, so this word never invalidates a record.
 * One 16-bit word, four carols, the two bytes the record grew by at CCR8. */
static uint16_t sc_speed_word(void)
{
    return (uint16_t)((uint16_t)set.spd[1] << 8 | set.spd[0]);
}
static int8_t sc_speed_get(uint8_t rec)
{
    return (int8_t)(((sc_speed_word() >> ((rec & 3u) * 4u)) & 0xFu) - 5u);
}
static void sc_speed_set(uint8_t rec, int8_t level)
{
    uint32_t shift = (uint32_t)(rec & 3u) * 4u;
    uint16_t w = (uint16_t)((sc_speed_word() & ~(0xFu << shift)) | ((uint16_t)(level + 5) << shift));
    set.spd[0] = (uint8_t)w; set.spd[1] = (uint8_t)(w >> 8);
}
static void sc_speed_turn(uint8_t rec, int32_t delta)
{
    int32_t v = (int32_t)sc_speed_get(rec) + delta;
    sc_speed_set(rec, (int8_t)(v < -5 ? -5 : v > 10 ? 10 : v));
    set_dirty = 1;
}
/* normal speed for every carol: nibble 10 (= 5 + 5) in all four slots */
static void sc_speed_reset(void)
{
    set.spd[0] = 0xAAu; set.spd[1] = 0xAAu;
}

/* The selectable sounds. 0..2 are synth (always there); 3..5 are the sampled
 * piano/flute/sax (resource clips 5/6/7). A fresh install defaults to PIANO;
 * an existing save keeps whatever the player picked. */
enum { SND_BELLS = 0, SND_CHOIR, SND_KAZOO, SND_PIANO, SND_FLUTE, SND_SAX, NSOUND };
static const char *const SND_NAME[NSOUND] = {"BELLS", "CHOIR", "KAZOO", "PIANO", "FLUTE", "SAX"};
/* the sound page's icon for each sound (art/gen_art.py writes them, art/png2c.py
 * converts them): the sprite, its palette and its size */
static const struct {
    const uint8_t *px;
    const uint16_t *pal;
    int w, h;
} SND_ICON[NSOUND] = {
    {ICON_BELLS_PX, ICON_BELLS_PAL, ICON_BELLS_W, ICON_BELLS_H},
    {ICON_CHOIR_PX, ICON_CHOIR_PAL, ICON_CHOIR_W, ICON_CHOIR_H},
    {ICON_KAZOO_PX, ICON_KAZOO_PAL, ICON_KAZOO_W, ICON_KAZOO_H},
    {ICON_PIANO_PX, ICON_PIANO_PAL, ICON_PIANO_W, ICON_PIANO_H},
    {ICON_FLUTE_PX, ICON_FLUTE_PAL, ICON_FLUTE_W, ICON_FLUTE_H},
    {ICON_SAX_PX, ICON_SAX_PAL, ICON_SAX_W, ICON_SAX_H},
};
#define PIANO_BASE 72          /* piano-c4.wav actually plays C5 (522 Hz), despite its name */
#define FLUTE_BASE 72          /* flute-c5.wav plays MIDI C5 */
#define SAX_BASE 58            /* sax-a3.wav plays MIDI A#3 */
#define SND_CLIP_PIANO 5u
#define SND_CLIP_FLUTE 6u
#define SND_CLIP_SAX 7u

static uint8_t snd_id(void) { return set.snd < NSOUND ? set.snd : SND_PIANO; }

/* The sound id (SND_*) -> the voice timbre (TIM_*). TIM_* is declared below,
 * so the mapping lives next to the voice code. */
static uint8_t snd_timbre(uint8_t id);

/* MIDI (USB and Bluetooth, channel 1): the keys you press send a note-on
 * with their velocity, the release a note-off. Demo/listen playback stays
 * internal, so a DAW sees only the player.
 *
 * The mode is in set.rsv[1]: what the app does with MIDI. The byte was "MIDI
 * out off" before (0 = on, 1 = off) and those two values keep their
 * meaning, so a save from then loads as it did: OUT and OFF. IN and BOTH are
 * the two new ones: IN takes the notes a phone or a computer sends over
 * Bluetooth (they play, and in YOUR TURN they count as your turns), BOTH does
 * that and sends the keys' notes out as well. */
enum { MIDI_OUT = 0, MIDI_OFF = 1, MIDI_IN = 2, MIDI_BOTH = 3, NMIDI };
static const char *const MIDI_NAME[NMIDI] = {"OUT", "OFF", "IN", "BOTH"};
static const uint8_t MIDI_NEXT[NMIDI] = {MIDI_IN, MIDI_OUT, MIDI_BOTH, MIDI_OFF};   /* the FX cycle: OFF, OUT, IN, BOTH */
static uint8_t midi_mode(void) { return set.rsv[1] < NMIDI ? set.rsv[1] : (uint8_t)MIDI_OUT; }
static uint8_t midi_out_on(uint8_t m) { return (uint8_t)(m == MIDI_OUT || m == MIDI_BOTH); }
static uint8_t midi_in_on(uint8_t m) { return (uint8_t)(m == MIDI_IN || m == MIDI_BOTH); }

/* A note out, to the links asked for: the mode has to allow it. */
static void midi_send(uint32_t pkt, uint32_t to)
{
    if (midi_out_on(midi_mode()))
        plat_midi_send(pkt, to);
}
static void midi_note_on(int32_t note, uint32_t vel)
{
    if (vel == 0u)
        vel = 100u;
    if (vel > 127u)
        vel = 127u;
    midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | vel << 24, TO_USB | TO_BLE);   /* BLE: if built with it */
}
static void midi_note_off(int32_t note)
{
    midi_send(0x08u | 0x80u << 8 | (uint32_t)note << 16, TO_USB | TO_BLE);
}
/* A note that came in over Bluetooth goes back to USB only: sent to
 * Bluetooth it would come straight back to the sender. */
static void midi_note_on_usb(int32_t note, uint32_t vel)
{
    if (vel == 0u)
        vel = 100u;
    if (vel > 127u)
        vel = 127u;
    midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | vel << 24, TO_USB);
}
static void midi_note_off_usb(int32_t note)
{
    midi_send(0x08u | 0x80u << 8 | (uint32_t)note << 16, TO_USB);
}

/* ------------------------------------------------------------------- data --- */
/* The four carols are editable text in songs/, compiled into song_data.h;
 * their chords stay in chord_data.h, made from the public-domain MIDIs. */
#define CAROL_DUR SONG_DUR
#define CAROLS SONG_NOTES
#define EIGHTH_MS 180u      /* one eighth note in the demo (quarter = 360 ms) */
#define PHRASE_GAP_MS 200u  /* breath after every 4-note phrase */
static const char *const CAROL_NAME[NCAROLS] = {"JINGLE BELLS", "DECK THE HALLS", "CAROL OF BELLS", "O CHRISTMAS TREE"};  /* CAROL OF BELLS: FONT_XS is 6px/char; 132 + "CAROL OF THE BELLS" would run past the song box (see the SELECT list draw) */

/* ------------------------------------------------------------------ voice --- */
/* TIM_PAD and TIM_BACKBELL back the demo; TIM_BASS, TIM_KICK and TIM_SHAKER
 * are the bed's own synth pieces. None are sounds the selector can pick. */
enum { TIM_BELLS, TIM_CHOIR, TIM_KAZOO, TIM_PIANO, TIM_FLUTE, TIM_SAX, TIM_PAD, TIM_BACKBELL,
       TIM_BASS, TIM_KICK, TIM_SHAKER, NTIM };
typedef struct {
    int32_t note;                        /* -1 = idle */
    float phase, mphase, level, age, vel;
    float vmix;                          /* this voice's share of the mix: many notes at once need headroom */
    float rel_age;                       /* age when a scheduled release began */
    float rel_scale;                     /* 1 = the game's long tail, <1 = a piano's shorter one */
    float atk_scale;                     /* 1 = the game's ~1 ms, >1 = a softer onset (the carol player) */
    uint32_t off_at;                     /* ms to release a note held for its written length; 0 = none */
    uint8_t timbre, held, releasing;     /* releasing: ringing out, not held */
    uint8_t arr_class;                   /* arrangement class: 0 lead, 1 chord, 2 bass; steal order */
    uint8_t bed;                         /* 0: none, 1: fading out, 2: a bed note */
    float bed_hold, bed_gain;            /* seconds it sounds, and its share of the bed's level */
    /* Sample playback (TIM_PIANO/FLUTE/SAX): the resource clip's bytes, with
     * a Q16 position stepping by pitch. s_step 0 and s_data 0 = synth fallback.
     * s_k is the anti-alias one-pole's mix: read back a clip faster than its
     * rate folds its top octaves across the band, and that is what sounds
     * harsh, so the more the clip is stretched up the lower it is filtered. */
    const uint8_t *s_data;
    uint32_t s_idx, s_frac, s_step, s_len;
    uint8_t s_w16;                       /* 1: the clip is signed 16-bit LE */
    uint8_t s_rev;                       /* 1: the clip reads backwards (K4's flipped tape) */
    uint32_t s_loop;                     /* slowed notes: rewind here when the clip runs out; 0 = no loop */
    float s_w;                           /* the note's written length in seconds: the mirror window */
    float s_lp, s_k;
} voice_t;
static voice_t voices[NVOICES];
#ifdef PLAT_HOST
/* The Step-1 bug-hunt trace: one ARRTRACE line per scheduled note when
 * FM1B_ARR_TRACE is set. voice_on records the slot it used and the note it
 * displaced, so the harness can count steals without guessing from the WAV. */
static int32_t arr_trace_stolen = -1;
static uint8_t arr_trace_stolen_class;
static int arr_trace_slot = -1;
static uint8_t arr_trace_on;
#endif
static volatile uint8_t voice_timbre = TIM_BELLS;

static uint8_t snd_timbre(uint8_t id)
{
    switch (id) {
    case SND_BELLS: return TIM_BELLS;
    case SND_CHOIR: return TIM_CHOIR;
    case SND_KAZOO: return TIM_KAZOO;
    case SND_PIANO: return TIM_PIANO;
    case SND_FLUTE: return TIM_FLUTE;
    case SND_SAX: return TIM_SAX;
    default: return TIM_PIANO;
    }
}
static float gain_now;

/* The menus want the background carol (bed_data.h, made from
 * tracks/silent-night.txt). app_frame sets the wish and runs the sequencer;
 * this stays as a flag because the host test's `ambient` key reports it. */
static volatile uint8_t amb_want;
#define BED_LEVEL 0.10f                  /* the bed sits well behind a played note */
static uint32_t bed_noise;               /* the shaker's deterministic noise source */
static uint32_t bed_cycle_at;            /* when the current tune-and-rest cycle began */
static volatile float bed_env_target;    /* set by the frame loop */
static float bed_env;                    /* eased per audio sample in app_render */
static volatile uint8_t sc_active, sc_rec_now, sc_filter, sc_wobble, sc_dust;
static volatile float sc_tape = 1.0f;    /* K4's pitch/readout factor: sqrt of the speed, Stage E */
static float sc_lp, sc_bp, sc_wow_ph, sc_flutter_ph, sc_crackle;  /* the audio thread's wear state */
static void bed_off(void);

static float note_inc(int32_t note) { return 440.0f * fm_exp2f((float)(note - 69) / 12.0f) / 44100.0f; }

/* Instrument sample lookup (per voice): same CSND payload as the clips below,
 * but without touching the one-shot clip player. clip id -> data/len/rate.
 * Payload v1 entries are 12 bytes (id, rate, offset, samples) with unsigned
 * 8-bit data; v2 entries are 16 (id, rate, width, reserved, offset, samples)
 * and may be 8- or signed 16-bit little-endian. out_w16 says which. */
static int samp_locate(uint16_t want, const uint8_t **out_data, uint32_t *out_len,
                       uint32_t *out_rate, uint8_t *out_w16)
{
    uint32_t len = 0, count, i, ver, esz;
    const uint8_t *res = plat_res(&len);
    *out_data = 0; *out_len = 0; *out_rate = 0; *out_w16 = 0;
    if (!res || len < 28u)
        return 0;
    if (*(const uint32_t *)res != 0x444E5343u)
        return 0;
    ver = *(const uint32_t *)(res + 4);
    if (ver != 1u && ver != 2u)
        return 0;
    esz = ver == 2u ? 16u : 12u;
    count = *(const uint32_t *)(res + 8);
    for (i = 0; i < count && 16u + i * esz + esz <= len; i++) {
        const uint8_t *e = res + 16u + i * esz;
        uint16_t id = (uint16_t)(e[0] | (e[1] << 8));
        uint16_t rate = (uint16_t)(e[2] | (e[3] << 8));
        uint32_t off, n;
        uint8_t w16 = 0;
        if (ver == 2u) {
            w16 = (uint8_t)((e[4] | (e[5] << 8)) == 16u);
            off = (uint32_t)e[8] | ((uint32_t)e[9] << 8) | ((uint32_t)e[10] << 16) | ((uint32_t)e[11] << 24);
            n = (uint32_t)e[12] | ((uint32_t)e[13] << 8) | ((uint32_t)e[14] << 16) | ((uint32_t)e[15] << 24);
        } else {
            off = (uint32_t)e[4] | ((uint32_t)e[5] << 8) | ((uint32_t)e[6] << 16) | ((uint32_t)e[7] << 24);
            n = (uint32_t)e[8] | ((uint32_t)e[9] << 8) | ((uint32_t)e[10] << 16) | ((uint32_t)e[11] << 24);
        }
        if (id == want && rate && off + n * (w16 ? 2u : 1u) <= len) {
            *out_data = res + off;
            *out_len = n;
            *out_rate = rate;
            *out_w16 = w16;
            return 1;
        }
    }
    return 0;
}
/* Pitch ratio Q16 for a semitone distance (C4 = 60): 2^(d/12) * 65536. */
static uint32_t ratio_q16(int32_t d)
{
    static const uint32_t R[41] = {
        20702u, 21931u, 23224u, 24591u, 26046u, 27585u, 29215u, 30941u, 32768u, /* -20..-12 */
        34703u, 36754u, 38924u, 41221u, 43657u, 46236u, 48968u, 51861u, 54926u, 58181u, 61621u, 65262u, /* -11..0? see below */
    };
    /* The table above is 2^((d+8)/12) * 65536 for d = -20..0; compute the rest from it. */
    (void)R;
    if (d < -36) d = -36;   /* the piano's clip is C5: the carols go down to MIDI 41 */
    if (d > 36) d = 36;
    {
        float r = 1.0f;
        int32_t k;
        for (k = 0; k < d; k++) r *= 1.0594631f;
        for (k = 0; k < -d; k++) r /= 1.0594631f;
        return (uint32_t)(r * 65536.0f + 0.5f);
    }
}

/* Returns the voice used, so the background carol can tag its own notes.
 * Steal order for a full pool: a bass note first, then a chord note, and the
 * lead last -- a carol's melody is the one thing that must not go missing. */
static int voice_on(int32_t note, uint32_t vel, uint8_t timbre, uint8_t held)
{
    uint32_t i, best = 0;
    uint8_t best_cls = 255u;
    int best_rel = -1;
    float oldest = -1.0f;
    for (i = 0; i < NVOICES; i++) {
        uint8_t cls = voices[i].arr_class;
        int rel = voices[i].releasing;
        if (voices[i].note < 0) { best = i; best_cls = cls; best_rel = rel; oldest = 0.0f; break; }
        /* class first (2 = bass dies for the band, 0 = lead held), then a
         * voice already releasing, then the oldest */
        if (best_rel < 0 || cls > best_cls || (cls == best_cls && rel > best_rel)
            || (cls == best_cls && rel == best_rel && voices[i].age > oldest)) {
            best = i; best_cls = cls; best_rel = rel; oldest = voices[i].age;
        }
    }
#ifdef PLAT_HOST
    arr_trace_slot = (int)best;
    arr_trace_stolen = voices[best].note;   /* >= 0: this voice was stolen */
    arr_trace_stolen_class = voices[best].arr_class;
#endif
    voices[best].note = note;
    voices[best].phase = 0.0f;
    voices[best].mphase = 0.0f;
    voices[best].level = 0.0f;
    voices[best].age = 0.0f;
    voices[best].vel = 0.55f + 0.45f * ((float)vel / 127.0f);   /* compress: light playing still speaks (demo uses 100) */
    voices[best].vmix = 1.0f;
    voices[best].timbre = timbre;
    voices[best].held = held;
    voices[best].releasing = 0;
    voices[best].rel_scale = 1.0f;
    voices[best].atk_scale = 1.0f;
    voices[best].off_at = 0;
    voices[best].bed = 0;
    voices[best].bed_hold = 0.0f;
    voices[best].bed_gain = 1.0f;
    voices[best].arr_class = 1;          /* neutral until the record tags its own notes */
    /* Sample setup for the sampled timbres; missing clip = synth fallback. */
    voices[best].s_data = 0;
    voices[best].s_idx = 0;
    voices[best].s_frac = 0;
    voices[best].s_step = 0;
    voices[best].s_len = 0;
    voices[best].s_w16 = 0;
    voices[best].s_rev = 0;
    voices[best].s_loop = 0;
    voices[best].s_w = 0.0f;
    voices[best].s_lp = 0.0f;
    voices[best].s_k = 0.0f;
    if (timbre == TIM_PIANO || timbre == TIM_FLUTE || timbre == TIM_SAX) {
        const uint8_t *data;
        uint32_t slen, rate;
        uint8_t w16;
        uint16_t clip = timbre == TIM_PIANO ? SND_CLIP_PIANO : timbre == TIM_FLUTE ? SND_CLIP_FLUTE : SND_CLIP_SAX;
        int32_t base = timbre == TIM_PIANO ? PIANO_BASE : timbre == TIM_FLUTE ? FLUTE_BASE : SAX_BASE;
        if (samp_locate(clip, &data, &slen, &rate, &w16)) {
            float r, cut;
            voices[best].s_data = data;
            voices[best].s_len = slen;
            voices[best].s_w16 = w16;
            voices[best].s_step = (uint32_t)((float)rate * ((float)ratio_q16(note - base) / 65536.0f) * 65536.0f / 44100.0f + 0.5f);
            if (voices[best].s_step == 0)
                voices[best].s_step = 1;
            /* s_step / 65536 is the clip's rate times the pitch ratio over the
             * 44.1 kHz output, so undoing the rate leaves the pitch ratio. */
            r = (float)voices[best].s_step / 65536.0f * 44100.0f / (float)rate;
            cut = r > 1.0f ? 12500.0f / r : 12500.0f;   /* gentle: the clips' own band ends at 11 kHz */
            if (cut < 1800.0f) cut = 1800.0f;
            if (cut > 17000.0f) cut = 17000.0f;
            voices[best].s_k = 1.0f - fm_exp2f(-9.064f * cut / 44100.0f);
        }
    }
    return (int)best;
}
/* A scheduled demo note rings out instead of being cut by the next note:
 * its envelope keeps decaying in app_render (extra release factor there),
 * and the voice frees itself after about a second. Player key releases
 * use the same path, so the fixed RELEASE tail governs both.
 * Only non-releasing voices are taken, so releasing the previous note
 * before starting the same pitch again can't silence the new one. */
static void voice_release(int32_t note)
{
    uint32_t i;
    for (i = 0; i < NVOICES; i++) {
        voice_t *vc = &voices[i];
        if (vc->note == note && !vc->releasing) {
            vc->releasing = 1;
            vc->held = 0;
            vc->rel_age = vc->age;
        }
    }
}
/* Release one voice by slot, not by pitch: a repeated melody note would
 * otherwise cut the new note when the old one's timer runs out. */
static void voice_release_slot(uint32_t i)
{
    voice_t *vc = &voices[i];
    if (vc->note < 0) return;
    vc->releasing = 1;
    vc->held = 0;
    vc->rel_age = vc->age;
    vc->off_at = 0;
}
/* A backing note starts in its release tail so it frees itself after the
 * usual ~1.2 s, instead of holding a voice for the rest of the game. Its
 * pitch is never the demo note's, so this can't cut the melody. */
static void voice_one_shot(int32_t note, uint32_t vel, uint8_t timbre)
{
    voice_on(note, vel, timbre, 0);
    voice_release(note);
}

/* --------------------------------------------------- recorded sounds --- */
/* One-shot sample playback from the resource region (art/make_res.py:
 * unsigned 8-bit (or 16-bit, width per clip) mono, with a small header:
 * magic "CSND", version, count and per-clip id/rate/width/offset/length).
 * The player streams in place from flash; plat_res reports 0 when the
 * region is missing or not this build's, and then there is simply no clip. */
#define SND_MAGIC 0x444E5343u          /* "CSND" */
#define SND_CLIP_INTRO 1u
#define SND_CLIP_GRUMP 2u
#define SND_CLIP_REWARD 3u
#define SND_CLIP_LOSE 4u
static const uint8_t *snd_data;        /* current clip's samples (in flash) */
static uint32_t snd_len;               /* samples in the current clip */
static uint32_t snd_rate;              /* the current clip's sample rate */
static uint32_t snd_idx, snd_frac;     /* position: sample index + Q16 fraction */
static uint32_t snd_step;              /* Q16 samples per output sample */
static uint8_t snd_rev;                /* 1: the clip plays backwards (Satan Mode's sounds) */
static int snd_on;

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
/* Find clip id in the resource region; 1 if found (and armed to play). */
static int snd_locate(uint16_t want)
{
    uint32_t len = 0, count, i, ver, esz;
    const uint8_t *res = plat_res(&len);
    snd_data = 0;
    snd_len = 0;
    if (!res || len < 28u)
        return 0;
    if (rd32(res) != SND_MAGIC)
        return 0;
    ver = rd32(res + 4);
    if (ver != 1u && ver != 2u)
        return 0;
    esz = ver == 2u ? 16u : 12u;
    count = rd32(res + 8);
    for (i = 0; i < count && 16u + i * esz + esz <= len; i++) {
        const uint8_t *e = res + 16u + i * esz;
        uint16_t id = rd16(e);
        uint16_t rate = rd16(e + 2);
        /* the speech and jingle clips are always 8-bit (a v2 width field
         * that says otherwise means this player was not built for it) */
        uint32_t off, nsamp;
        if (ver == 2u) {
            if (rd16(e + 4) != 8u)
                continue;
            off = rd32(e + 8);
            nsamp = rd32(e + 12);
        } else {
            off = rd32(e + 4);
            nsamp = rd32(e + 8);
        }
        if (id == want && rate && off + nsamp <= len) {
            snd_data = res + off;
            snd_len = nsamp;
            snd_rate = rate;
            /* source samples consumed per output sample at 44.1 kHz, Q16:
             * a 22050 Hz clip advances half a sample per output sample */
            snd_step = ((uint32_t)rate << 16) / 44100u;
            return 1;
        }
    }
    return 0;
}

static void snd_start(void)
{
    snd_idx = 0;
    snd_frac = 0;
    snd_rev = 0;
    snd_on = 1;
}
static void snd_play_id(uint16_t id)
{
    if (!snd_locate(id))
        return;
    snd_start();
}
static void snd_play_rev(uint16_t id)   /* the clip's samples, backwards (Satan Mode) */
{
    if (!snd_locate(id))
        return;
    snd_idx = snd_len - 1u;
    snd_frac = 0;
    snd_rev = 1;
    snd_on = 1;
}
static void snd_stop(void) { snd_on = 0; }

static float snd_next(void)   /* next sample at the output rate, or 0 when done */
{
    float a, b, f;
    uint32_t tot;
    if (!snd_on)
        return 0.0f;
    if (snd_rev) {
        /* the same Q16 walk, mirrored: the position falls from snd_len-1,
         * each output sample stepping snd_step back through the clip */
        a = (float)snd_data[snd_idx] - 128.0f;
        b = snd_idx ? (float)snd_data[snd_idx - 1u] - 128.0f : a;
        f = (float)snd_frac / 65536.0f;
        tot = snd_frac + snd_step;
        if ((tot >> 16) > snd_idx) {
            snd_on = 0;
            return 0.0f;
        }
        snd_idx -= tot >> 16;
        snd_frac = tot & 0xFFFFu;
        return (a + (b - a) * f) / 128.0f * 0.75f;
    }
    if (snd_idx >= snd_len) {
        snd_on = 0;
        return 0.0f;
    }
    a = (float)snd_data[snd_idx] - 128.0f;
    b = (snd_idx + 1 < snd_len) ? (float)snd_data[snd_idx + 1] - 128.0f : a;
    f = (float)snd_frac / 65536.0f;
    tot = snd_frac + snd_step;
    snd_idx += tot >> 16;
    snd_frac = tot & 0xFFFFu;
    return (a + (b - a) * f) / 128.0f * 0.75f;
}

#ifdef PLAT_HOST
static float sc_sat_peak;                  /* the loudest pre-soft-clip sum while Santa plays */
static uint32_t sc_sat_over, sc_sat_tot;   /* samples the soft clip bent, and all it saw */
#endif

/* One clip sample of a sampled voice, 8-bit unsigned or 16-bit signed LE.
 * always_inline: the audio render runs from RAM and may not call out. */
static inline __attribute__((always_inline)) float samp_at(const voice_t *vc, uint32_t i)
{
    if (vc->s_w16)
        return (float)(int32_t)(int16_t)(vc->s_data[2u*i] | (vc->s_data[2u*i+1u] << 8)) / 32768.0f;
    return ((float)vc->s_data[i] - 128.0f) / 128.0f;
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, v;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;   /* sound is always on; MASTER is the volume */
    float atk = 0.001f * fm_exp2f(25.0f / 12.0f);              /* fixed ATTACK (the old default 25 => ~1 ms) */
    float rlim = 0.05f + 50.0f * 0.0145f;                      /* fixed RELEASE (the old default 50 => 0.775 s) */
    for (i = 0; i < n; i++) {
        float s = 0.0f, sc_pm;
        bed_env += (bed_env_target - bed_env) * 0.001f;   /* ~23 ms: a smooth fade, not 60 Hz steps */
        {
            /* K2, one factor for all voices: it bends the synthesised notes and,
             * crucially, the rate the instrument clips are read at -- the carol
             * is all sampled piano, so a wobble that only moved the synth's
             * phase changed nothing you could hear. K4 rides the same factor:
             * the tape's speed moves pitch and readout together, per sample, so
             * turning the knob glides the note that is already sounding. */
            /* Stronger wow: ~5.5% peak deviation (was ~2.8%), a full semitone
             * of drift at level 10, and the flutter carries more of it (0.3)
             * so the fast ripple reads alongside the slow bend. */
            float d = sc_active && sc_wobble ? 0.055f * (float)sc_wobble / 10.0f : 0.0f;
            sc_pm = d > 0.0f ? 1.0f + d * (0.7f * fm_sinf(sc_wow_ph) + 0.3f * fm_sinf(sc_flutter_ph)) : 1.0f;
            sc_pm *= sc_tape;
        }
        if (sc_active) {                                 /* a slow wow and a little flutter */
            sc_wow_ph += 0.00010f;                        /* ~0.7 Hz */
            sc_flutter_ph += 0.00071f;                    /* ~5 Hz */
        }
        for (v = 0; v < NVOICES; v++) {
            voice_t *vc = &voices[v];
            float env, w, vs = 0.0f, rel = 1.0f, ramp;
            if (vc->note < 0) {
                vc->level *= 0.999f;
                continue;
            }
            vc->age += 1.0f / 44100.0f;
            if (vc->releasing) {           /* ring-out: RELEASE sets the audible tail */
                float lim = rlim * vc->rel_scale;
                float ra = vc->age - vc->rel_age;
                if (ra > lim * 1.5f) { vc->note = -1; vc->releasing = 0; continue; }
                rel = fm_exp2f(-ra * 3.0f / lim);
            }
            {
                float a_lim = atk * vc->atk_scale;
                ramp = vc->age < a_lim ? vc->age / a_lim : 1.0f;
            }
            if (ramp < 0.0f) ramp = 0.0f;
            /* Fixed envelope (the old defaults 25/50): attack, decay and
             * release are constant, with no user page. */
            {
                float afact = 0.75f;    /* 0.25 + 25/50 */
                float dfact = 1.25f;    /* 0.25 + 50/50 */
                float a_age = vc->age / (afact > 0.0f ? afact : 1.0f);
                float d_age = vc->age * dfact;
                (void)a_age;
                w = note_inc(vc->note);
                w *= sc_pm;
                vc->phase += w;
                if (vc->phase >= 1.0f) vc->phase -= 1.0f;
                vc->mphase += w * 3.5f;
                if (vc->mphase >= 1.0f) vc->mphase -= 1.0f;
                switch (vc->timbre) {
                case TIM_BELLS: {              /* softened: low FM index, quiet bright partial, gentle click */
                    float idx = 1.2f * fm_exp2f(-d_age * 4.0f);
                    env = vc->held ? (0.25f + 0.75f * fm_exp2f(-d_age * 4.0f)) : fm_exp2f(-d_age * 2.2f);
                    vs += fm_sinf((vc->phase + idx * fm_sinf(vc->mphase * 6.2831853f)) * 6.2831853f) * env * 0.32f * vc->vel * ramp;
                    vs += fm_sinf(vc->phase * 2.76f * 6.2831853f) * fm_exp2f(-d_age * 8.0f) * 0.08f * vc->vel * ramp;
                    vs += fm_sinf(vc->phase * 5.4f * 6.2831853f) * fm_exp2f(-vc->age * 250.0f) * 0.08f * vc->vel * ramp;
                    break;
                }
                case TIM_CHOIR: {              /* 3 detuned sines + fifth, slow attack, vibrato */
                    float vib = 0.0025f * fm_sinf(vc->age * 31.4f);   /* ~5 Hz vibrato */
                    float ph = vc->phase + vib;
                    vs += (fm_sinf(ph * 6.2831853f)
                          + 0.7f * fm_sinf((ph + vc->age * 0.8f) * 6.2831853f)
                          + 0.5f * fm_sinf((ph - vc->age * 0.6f) * 6.2831853f)
                          + 0.35f * fm_sinf(ph * 1.5f * 6.2831853f)) * ramp * 0.20f * vc->vel;
                    break;
                }
                case TIM_PIANO:
                case TIM_FLUTE:
                case TIM_SAX: {
                    /* The sampled piano/flute/sax (clips 5/6/7, C4/C5/A#3 bases):
                     * pitch-shifted readout with the fixed envelope. Missing
                     * clip = the bells fallback below. 8-bit clips carry the
                     * shaped hiss the low-pass mostly buries; the piano is
                     * stored 16-bit because its decay tail is exactly where
                     * that floor was audible as mild static on the note. */
                    if (!vc->s_data) {
                        float idx = 1.2f * fm_exp2f(-d_age * 4.0f);
                        env = vc->held ? (0.25f + 0.75f * fm_exp2f(-d_age * 4.0f)) : fm_exp2f(-d_age * 2.2f);
                        vs += fm_sinf((vc->phase + idx * fm_sinf(vc->mphase * 6.2831853f)) * 6.2831853f) * env * 0.32f * vc->vel * ramp;
                        break;
                    }
                    {
                        float k = 0.5f + dfact * 0.5f;
                        /* The note's own clock rides the tape. Its written length
                         * was stretched by the speed, and the clip reads at the
                         * tape rate, so the shaping has to run in tape seconds
                         * too -- in real time a 0.2x note faded to nothing two
                         * seconds into a five-second one, which is the "muted
                         * slow mode" this replaced. (The tempo now floors at
                         * 0.4x, so tp is at worst ~0.63.) */
                        float tp = sc_tape;
                        /* A flipped tape swells into the clip's strike at the
                         * head instead of decaying from its tail: the same
                         * shaping, mirrored around the written length, and it
                         * rests at full level once the window is over (the
                         * release fades it, right after the struck peak). */
                        float dec = vc->s_rev ? (vc->age < vc->s_w ? fm_exp2f(-(vc->s_w - vc->age) * tp * k) : 1.0f)
                                              : (vc->held == 2u ? vc->level
                                                                 : fm_exp2f(-vc->age * tp * k));
                        uint32_t step = sc_pm == 1.0f ? vc->s_step
                                                  : (uint32_t)((float)vc->s_step * sc_pm);
                        float samp = 0.0f;
                        if (step == 0) step = 1;
                        if (vc->s_rev ? vc->s_idx > 0u : vc->s_idx < vc->s_len) {
                            float f = (float)vc->s_frac / 65536.0f;
                            uint32_t tot = vc->s_frac + step;
                            uint32_t ia = vc->s_idx, ib;
                            float a, b;
                            if (vc->s_rev) {
                                ib = ia - 1u;                     /* the guard leaves s_idx > 0 */
                                if ((tot >> 16) > ia) {           /* the head passes sample 0 */
                                    vc->s_idx = 0u;
                                    vc->s_frac = 0u;
                                } else {
                                    vc->s_idx = ia - (tot >> 16);
                                    vc->s_frac = tot & 0xFFFFu;
                                }
                            } else {
                                ib = ia + 1u;
                                vc->s_idx += tot >> 16;
                                vc->s_frac = tot & 0xFFFFu;
                                if (ib >= vc->s_len) ib = ia;
                            }
                            a = samp_at(vc, ia);
                            b = samp_at(vc, ib);
                            samp = (a + (b - a) * f) * 0.65f;
                            /* one-pole, then use the filtered value: the clip's
                             * top octaves are the harsh part of a fast read */
                            vc->s_lp += vc->s_k * (samp - vc->s_lp);
                            samp = vc->s_lp;
                        } else if (vc->s_loop && !vc->s_rev) {
                            vc->s_idx = vc->s_loop;      /* the clip ran out inside the note:
                                                          * rewind the head into the tail and keep
                                                          * reading. s_lp carries across the seam,
                                                          * so the join is a breath, not a click. */
                            if (vc->held != 2u) {        /* first wrap: freeze the shaping at the
                                                          * level the tape reached; a held note under
                                                          * the head keeps sounding, and the release
                                                          * (off_at) fades that hold like any tail */
                                vc->held = 2u;
                                vc->level = fm_exp2f(-vc->age * sc_tape * k);
                            }
                            samp = vc->s_lp;
                        } else {
                            if (!vc->s_rev)
                                vc->s_idx = vc->s_len;    /* clip over: the envelope tail is all that is left */
                            vc->s_lp *= 0.85f;            /* the filter's last charge rings out, not a hard stop */
                            samp = vc->s_lp;
                        }
                        vs += samp * ramp * dec * vc->vel;
                    }
                    break;
                }
                case TIM_PAD: {                /* the demo's soft fifth: a sine and a quiet fifth above it */
                    vs += (fm_sinf(vc->phase * 6.2831853f)
                           + 0.35f * fm_sinf(vc->phase * 1.5f * 6.2831853f))
                          * 0.10f * vc->vel * ramp;
                    break;
                }
                case TIM_BACKBELL: {           /* a low, soft bell under the demo melody */
                    float idx = 0.45f * fm_exp2f(-vc->age * 4.0f);
                    float mod = fm_sinf(vc->phase * 2.0f * 6.2831853f);   /* gentle 2:1, not the bright 3.5x */
                    vs += fm_sinf((vc->phase + idx * mod) * 6.2831853f)
                          * 0.014f * vc->vel * ramp;
                    break;
                }
                case TIM_BASS: {               /* the bed's plucked low string: sine plus a quiet octave */
                    float env = fm_exp2f(-vc->age * 2.8f);
                    vs += (fm_sinf(vc->phase * 6.2831853f)
                           + 0.18f * fm_sinf(vc->phase * 2.0f * 6.2831853f))
                          * env * 0.16f * vc->vel * ramp;
                    break;
                }
                case TIM_KICK: {               /* a short drum: the pitch falls away under the hit */
                    float f = 44.0f + 95.0f * fm_exp2f(-vc->age * 26.0f);
                    vc->phase -= w;            /* replace the note's steady phase step */
                    vc->phase += f / 44100.0f;
                    if (vc->phase >= 1.0f) vc->phase -= 1.0f;
                    vs += fm_sinf(vc->phase * 6.2831853f)
                          * fm_exp2f(-vc->age * 19.0f) * 0.26f * vc->vel * ramp;
                    break;
                }
                case TIM_SHAKER: {             /* high-passed noise, a dry tick that dies at once.
                                                 * Half the raw crackle is smoothed first: at full
                                                 * width it was the bed's random sharp hiss, louder
                                                 * than its own quiet mix should carry. */
                    float nz, hp;
                    bed_noise = bed_noise * 1664525u + 1013904223u;
                    nz = (float)(bed_noise >> 16) / 32768.0f - 1.0f;
                    hp = nz - vc->mphase;
                    vc->mphase = nz;
                    vc->s_lp += 0.3f * (hp - vc->s_lp);      /* vc->s_lp rests unused on synth voices */
                    vs += (hp * 0.5f + vc->s_lp * 0.5f) * fm_exp2f(-vc->age * 30.0f) * 0.055f * vc->vel * ramp;
                    break;
                }
                default: {                     /* kazoo: triangle-ish, detuned, wobble, harmonic bite */
                    float p = vc->phase + 0.004f * fm_sinf(vc->age * 40.0f);
                    vs += (4.0f * fm_fabsf(p - 0.5f) - 1.0f) * ramp * 0.38f * vc->vel;
                    vs += fm_sinf(p * 3.0f * 6.2831853f) * ramp * 0.10f * vc->vel;
                    break;
                }
                }
            }
            if (vc->bed == 2u) {
                /* A bed note lasts its written length, then leaves a gap:
                 * that silence is the rhythm, not a ringing-overlap blur. */
                float a = vc->age, h = vc->bed_hold, fade = 0.06f;
                float env = a < h - fade ? 1.0f : (a < h ? (h - a) / fade : 0.0f);
                if (env <= 0.0f) { vc->note = -1; vc->bed = 0; continue; }
                vs *= env;
            }
            if (vc->bed) vs *= BED_LEVEL * vc->bed_gain * bed_env;   /* behind the game, breathing */
            s += vs * rel * vc->vmix;
        }
        if (sc_active && sc_filter > 0u) {
            /* K1: one smooth sweep, warm low-pass through a resonant middle to
             * a thin, present high-pass. 0 is a bypass, 10 goes far. */
            float t = (float)sc_filter / 10.0f, f, d, low, high;
            if (t <= 0.5f) {
                float u = t * 2.0f;
                f = 0.44f - 0.40f * u; d = 1.20f - 1.02f * u;   /* deep at 10: a blanket, not a hint */
            } else {
                float u = (t - 0.5f) * 2.0f;
                f = 0.04f + 0.34f * u; d = 0.18f + 0.42f * u;   /* thin telephone treble with ring */
            }
            low = sc_lp + f * sc_bp;
            high = s - low - d * sc_bp;
            sc_bp += f * high;
            sc_lp = low;
            s = t <= 0.5f ? low : high;
        } else { sc_lp = 0.0f; sc_bp = 0.0f; }
        if (sc_active && sc_dust > 0u) {     /* K3: hiss and crackle; 0 is dead silence, 10 is a storm */
            float t = (float)sc_dust / 10.0f;
            bed_noise = bed_noise * 1664525u + 1013904223u;
            s += ((float)(bed_noise >> 16) / 32768.0f - 1.0f) * 0.08f * t;
            if ((bed_noise & 0xFFFFu) < (uint32_t)(60.0f * t))
                sc_crackle = 1.2f * t;       /* past the soft clip's knee: a real pop, not a tick */
            s += sc_crackle;
            sc_crackle *= 0.990f;
        } else sc_crackle = 0.0f;
        s += snd_next();                   /* recorded sounds (Santa/SFX), through the same gain */
#ifdef PLAT_HOST
        {
            float m = fm_fabsf(s);
            if (sc_active) {
                sc_sat_tot++;
                if (m > sc_sat_peak) sc_sat_peak = m;
                if (m > 0.68f) sc_sat_over++;   /* tanh(1.5): audibly bent */
            }
        }
#endif
        s = fm_tanhf(s * 2.2f) * 0.62f;    /* soft-clip: louder without harsh clipping when voices stack */
        gain_now += (gain - gain_now) * 0.004f;   /* ~6 ms: MASTER answers at once, no click */
        s *= gain_now;
        lr[2 * i] = (int32_t)s;
        lr[2 * i + 1] = (int32_t)s;
    }
}

void app_panic(void)
{
    uint32_t i;
    amb_want = 0;                         /* silence everything before the flash is rewritten */
    bed_off();
    snd_stop();                          /* a resource write may be coming: the region stops sounding */
    for (i = 0; i < NVOICES; i++)
        voices[i].note = -1;
}

/* --------------------------------------------------------------- settings --- */
static void settings_defaults(void)
{
    uint32_t i;
    set.magic = SET_MAGIC;
    for (i = 0; i < NCAROLS; i++) { set.best_score[i] = 0; set.best_level[i] = 0; }
    set.last_w1 = 0; set.last_w2 = 0;
    set.sound_on = 1; set.leds_on = 1;
    set.rsv[0] = MODE_MEDIUM; set.rsv[1] = MIDI_OUT;
    set.snd = SND_PIANO;
    set.env_a = 0u; set.env_d = 0u; set.env_r = 0u;   /* low bytes of the 0..10 knobs: all off */
    set.knob_hi[0] = 0u; set.knob_hi[1] = 0u; set.knob_hi[2] = 0u;
    set.grain = TEMPO_15;                /* the dead grain byte: demo speed, 1.5x by default;
                                          * Santa Clause's records ride the same tempo */
    set.staff = 1u;                      /* the staff comes on with the game */
    sc_speed_reset();                    /* K4: every carol at normal speed */
}
static int load_settings_v3_upgrade(void);  /* defined below: CCR3 -> CCR4 */
static int load_settings_v4_upgrade(void);  /* defined below: CCR4 -> CCR5 */
static int load_settings_v5_upgrade(void);  /* defined below: CCR5 -> CCR6 */
static int load_settings_v7_upgrade(void);  /* defined below: CCR7 -> CCR8 (K4's speed word) */
static int load_settings_v6_upgrade(void);  /* defined below: CCR6 -> CCR7 (0..10 knobs) */
static int load_settings(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set && set.magic == SET_MAGIC
        && set.sound_on <= 1u && set.leds_on <= 1u && set.last_w1 < NWORDS && set.last_w2 < NWORDS
        && set.rsv[0] < NMODES && set.rsv[1] < NMIDI && set.snd < NSOUND && set.staff <= 1u
        && set.grain <= 100u && sc_knobs_valid())
        return 1;
    if (load_settings_v7_upgrade())
        return 2;
    if (load_settings_v6_upgrade())
        return 2;
    if (load_settings_v5_upgrade())
        return 2;
    if (load_settings_v4_upgrade()) {
        sc_knobs_upgrade_2bit();
        return 2;
    }
    {
        settings_legacy_t old;
        if (plat_store_load(OBJ_SETTINGS, &old, sizeof old) == (int)sizeof old && old.magic == SET_MAGIC_OLD
            && old.last_w1 < NWORDS && old.last_w2 < NWORDS && old.rsv[0] < NMODES && old.rsv[1] <= 1u) {
            settings_defaults();
            set.best_score[0] = old.best_score[0];
            set.best_score[1] = old.best_score[1];
            set.best_score[2] = old.best_score[2];
            set.best_level[0] = old.best_level[0];
            set.best_level[1] = old.best_level[1];
            set.best_level[2] = old.best_level[2];
            set.last_w1 = old.last_w1; set.last_w2 = old.last_w2;
            set.sound_on = old.sound_on; set.leds_on = old.leds_on;
            set.rsv[0] = old.rsv[0]; set.rsv[1] = old.rsv[1];
            return 2;   /* upgraded: caller marks dirty so the new shape is saved soon */
        }
    }
    if (load_settings_v3_upgrade()) {
        sc_knobs_upgrade_2bit();
        return 2;
    }
    settings_defaults();
    return 0;
}
static int load_settings_v7_upgrade(void)
{
    /* CCR7: today's record minus the speed word. Every setting keeps its
     * bytes; K4 starts each carol at normal speed. */
    settings_v7_t old;
    uint32_t i;
    if (plat_store_load(OBJ_SETTINGS, &old, sizeof old) != (int)sizeof old || old.magic != SET_MAGIC_V7
        || old.sound_on > 1u || old.leds_on > 1u || old.last_w1 >= NWORDS || old.last_w2 >= NWORDS
        || old.rsv[0] >= NMODES || old.rsv[1] >= NMIDI || old.snd >= NSOUND || old.staff > 1u
        || old.grain > 100u)
        return 0;
    set.magic = SET_MAGIC;
    for (i = 0; i < NCAROLS; i++) {
        set.best_score[i] = old.best_score[i];
        set.best_level[i] = old.best_level[i];
    }
    set.last_w1 = old.last_w1; set.last_w2 = old.last_w2;
    set.sound_on = old.sound_on; set.leds_on = old.leds_on;
    set.rsv[0] = old.rsv[0]; set.rsv[1] = old.rsv[1];
    set.snd = old.snd;
    set.env_a = old.env_a; set.env_d = old.env_d; set.env_r = old.env_r;
    set.knob_hi[0] = old.knob_hi[0]; set.knob_hi[1] = old.knob_hi[1]; set.knob_hi[2] = old.knob_hi[2];
    set.grain = old.grain; set.staff = old.staff;
    sc_speed_reset();
    return 1;
}
static int load_settings_v6_upgrade(void)
{
    /* CCR6: same record shape as CCR7; only the knob meaning changed. The old
     * nibble v meant level v+1 with effect v/9; spread it over 0..10 as
     * round(10v/9), so a worn carol stays about equally worn and the old
     * cleanest setting (v=0) becomes the new off. */
    uint8_t k, r;
    uint32_t i;
    settings_v7_t old;
    if (plat_store_load(OBJ_SETTINGS, &old, sizeof old) != (int)sizeof old || old.magic != SET_MAGIC_V6
        || old.sound_on > 1u || old.leds_on > 1u || old.last_w1 >= NWORDS || old.last_w2 >= NWORDS
        || old.rsv[0] >= NMODES || old.rsv[1] >= NMIDI || old.snd >= NSOUND || old.staff > 1u
        || old.grain > 100u)
        return 0;
    set.magic = SET_MAGIC;
    for (i = 0; i < NCAROLS; i++) {
        set.best_score[i] = old.best_score[i];
        set.best_level[i] = old.best_level[i];
    }
    set.last_w1 = old.last_w1; set.last_w2 = old.last_w2;
    set.sound_on = old.sound_on; set.leds_on = old.leds_on;
    set.rsv[0] = old.rsv[0]; set.rsv[1] = old.rsv[1];
    set.snd = old.snd;
    set.env_a = old.env_a; set.env_d = old.env_d; set.env_r = old.env_r;
    set.knob_hi[0] = old.knob_hi[0]; set.knob_hi[1] = old.knob_hi[1]; set.knob_hi[2] = old.knob_hi[2];
    set.grain = old.grain; set.staff = old.staff;
    for (k = 0; k < 3u; k++)
        for (r = 0; r < NCAROLS; r++) {
            uint8_t v = sc_knob_nibble(k, r);
            if (v > 9u) v = 9u;
            sc_knob_set(r, k, (uint8_t)((20u * v + 9u) / 18u));   /* round(10v/9) */
        }
    sc_speed_reset();
    return 1;
}
static int load_settings_v5_upgrade(void)
{
    /* CCR5: every byte but the knobs keeps its meaning; the old two-bit
     * levels become 1, 4, 7 or 10 and need the three new high bytes. */
    settings_v5_t old;
    if (plat_store_load(OBJ_SETTINGS, &old, sizeof old) != (int)sizeof old || old.magic != SET_MAGIC_V5
        || old.sound_on > 1u || old.leds_on > 1u || old.last_w1 >= NWORDS || old.last_w2 >= NWORDS
        || old.rsv[0] >= NMODES || old.rsv[1] >= NMIDI || old.snd >= NSOUND || old.staff > 1u
        || old.grain > 100u)
        return 0;
    set.magic = SET_MAGIC;
    set.best_score[0] = old.best_score[0]; set.best_score[1] = old.best_score[1];
    set.best_score[2] = old.best_score[2]; set.best_score[3] = old.best_score[3];
    set.best_level[0] = old.best_level[0]; set.best_level[1] = old.best_level[1];
    set.best_level[2] = old.best_level[2]; set.best_level[3] = old.best_level[3];
    set.last_w1 = old.last_w1; set.last_w2 = old.last_w2;
    set.sound_on = old.sound_on; set.leds_on = old.leds_on;
    set.rsv[0] = old.rsv[0]; set.rsv[1] = old.rsv[1];
    set.snd = old.snd;
    set.grain = old.grain; set.staff = old.staff;
    set.env_a = old.env_a; set.env_d = old.env_d; set.env_r = old.env_r;
    sc_knobs_upgrade_2bit();                 /* reads the old bytes before it rewrites them */
    sc_speed_reset();
    return 2;
}
static int load_settings_v4_upgrade(void)
{
    /* CCR4 (pre-staff): the scores, the mode, MIDI and the sound keep their
     * bytes; the staff byte comes in as the default (on). */
    settings_v4_t old;
    if (plat_store_load(OBJ_SETTINGS, &old, sizeof old) == (int)sizeof old && old.magic == SET_MAGIC_V4
        && old.sound_on <= 1u && old.leds_on <= 1u && old.last_w1 < NWORDS && old.last_w2 < NWORDS
        && old.rsv[0] < NMODES && old.rsv[1] <= 1u && old.snd < NSOUND
        && old.env_a <= 100u && old.env_d <= 100u && old.env_r <= 100u && old.grain <= 100u) {
        settings_defaults();
        set.best_score[0] = old.best_score[0];
        set.best_score[1] = old.best_score[1];
        set.best_score[2] = old.best_score[2];
        set.best_score[3] = old.best_score[3];
        set.best_level[0] = old.best_level[0];
        set.best_level[1] = old.best_level[1];
        set.best_level[2] = old.best_level[2];
        set.best_level[3] = old.best_level[3];
        set.last_w1 = old.last_w1; set.last_w2 = old.last_w2;
        set.sound_on = old.sound_on; set.leds_on = old.leds_on;
        set.rsv[0] = old.rsv[0]; set.rsv[1] = old.rsv[1];
        set.snd = old.snd;
        set.env_a = old.env_a; set.env_d = old.env_d; set.env_r = old.env_r;
        set.grain = old.grain;
        return 2;
    }
    return 0;
}
static int load_settings_v3_upgrade(void)
{
    /* CCR3 (3-carol): keep the three scores/levels and the sound pages. */
    settings_v3_t old;
    if (plat_store_load(OBJ_SETTINGS, &old, sizeof old) == (int)sizeof old && old.magic == SET_MAGIC_V3
        && old.sound_on <= 1u && old.leds_on <= 1u && old.last_w1 < NWORDS && old.last_w2 < NWORDS
        && old.rsv[0] < NMODES && old.rsv[1] <= 1u && old.snd < NSOUND
        && old.env_a <= 100u && old.env_d <= 100u && old.env_r <= 100u && old.grain <= 100u) {
        settings_defaults();
        set.best_score[0] = old.best_score[0];
        set.best_score[1] = old.best_score[1];
        set.best_score[2] = old.best_score[2];
        set.best_level[0] = old.best_level[0];
        set.best_level[1] = old.best_level[1];
        set.best_level[2] = old.best_level[2];
        set.last_w1 = old.last_w1; set.last_w2 = old.last_w2;
        set.sound_on = old.sound_on; set.leds_on = old.leds_on;
        set.rsv[0] = old.rsv[0]; set.rsv[1] = old.rsv[1];
        set.snd = old.snd;
        set.env_a = old.env_a; set.env_d = old.env_d; set.env_r = old.env_r;
        set.grain = old.grain;
        return 2;
    }
    return 0;
}
static int save_settings(void)
{
    if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) { set_dirty = 0; return 1; }
    return 0;
}

void app_init(void)
{
    int upgraded = load_settings();
    if (upgraded == 2)
        set_dirty = 1;
    voice_timbre = TIM_BELLS;
    {
        uint32_t i;
        for (i = 0; i < NVOICES; i++) {
            voices[i].note = -1;
            voices[i].level = 0.0f;
            voices[i].age = 0.0f;
        }
    }
}

/* the backup/restore hooks (device/backup.c): the saved objects are the
 * settings/scores; a backup is never refused, and a restore reloads. */
int app_backup_playing(void) { return 0; }
void app_backup_flush(void)
{
    if (set_dirty)
        save_settings();
}
void app_backup_hold(int on) { (void)on; }
void app_backup_restored(void)
{
    load_settings();
    set_dirty = 0;
}

/* --------------------------------------------------------------------- UI --- */
enum { ST_TITLE, ST_LISTEN, ST_PLAY, ST_GRUMP, ST_RESULT, ST_SONGDONE, ST_SOUND, ST_SCAN, ST_SATAN,
       ST_SANTA, NST };
#define STAFF_N 12                       /* staff entries at most; the oldest drops off */
typedef struct {
    int8_t step;                         /* the diatonic step above C4 */
    uint8_t sharp, miss;                 /* a black key, and a miss (in the crimson) */
    uint8_t start;                       /* the eighth it started at, since the turn began */
    uint8_t len;                         /* its length in eighths */
} staff_ent_t;
static struct {
    uint8_t state;
    uint8_t carol;
    uint16_t level;
    uint32_t score;
    uint8_t combo, misses, hits;
    uint8_t perfect, new_best;           /* the level clear's callouts */
    uint32_t flash_until;                /* how long the LEVEL CLEAR callout stays */
    uint32_t redeemed_until;             /* the Satan clear's callout on the next LISTEN */
    uint8_t clear_idx;                   /* LEVEL CLEAR's success phrase: 8 = done */
    uint32_t clear_at;                   /* when its next note starts */
    uint8_t frosty_melt;                 /* how far Frosty has melted: 0 whole, 1 slumped, 2 a puddle */
    uint8_t expect_idx;                  /* next expected note in the song prefix */
    uint32_t listen_at, listen_idx;      /* listen playback scheduling */
    uint32_t led_at;                     /* when the sounding listen note started (LED blink) */
    uint32_t grump_until;
    uint8_t grump_snd;                   /* Grump/Satan Mode: 1 = a recorded clip is playing, 0 = kazoo fallback */
    uint8_t grump_stage;                 /* Grump/Satan sound sequence: 0 = lose clip, 1 = jeer clip */
    uint8_t grumps;                      /* Grump visits this song; the third sends you to Satan Mode */
    uint8_t satan;                       /* Satan Mode: the level plays backwards until you clear it */
    uint32_t satan_at;                   /* the frame Satan Mode began: the devil's wave starts here */
    uint8_t msg_kind;                    /* last announcement kind, for tests */
    uint8_t jingle_idx;                  /* celebration jingle progress (255 = done) */
    uint32_t jingle_at;
    uint32_t wave_at;                    /* the frame the level cleared: Santa's wave starts there */
    float conf_x[40], conf_y[40], conf_vx[40], conf_vy[40];
    uint8_t conf_c[40], conf_life[40];
    uint8_t conf_wave;                    /* the confetti wave that is still to come (0: none) */
    uint32_t conf_at;                     /* when it comes */
    uint32_t keys, btn;
    uint32_t key_good;                     /* held keys correct at press (YOUR TURN only; coloured dots) */
    /* the staff's notes, oldest first: what the demo and the player played */
    staff_ent_t st[STAFF_N];
    uint8_t st_n;
    uint8_t st_pos;                         /* the eighth the staff is at: where the next note starts */
    uint8_t qr_carol, qr_level;             /* the badge on the scan screen: the carol and the level */
    uint8_t qr_from;                        /* the screen the scan screen came from (PLAY goes back) */
    uint32_t songdone_at;                   /* when the song was finished: the celebration, then the badge */
    uint8_t redraw;
    uint8_t sc_rec, sc_prev_carol, sc_on;             /* Santa Clause: song, game's song, playing */
    uint8_t sc_flip;                   /* 1 while the record runs backwards: the devil's touch */
    uint32_t sc_flip_at;               /* the frame the flip engaged: the devil's entrance */
    uint32_t sc_step, sc_next_at;                     /* the song's note clock */
    uint8_t song_loaded, song_notes[SONG_N][SONG_LEN], song_dur[SONG_N][SONG_LEN];
    uint8_t song_bass[SONG_N][SONG_BASS_N][2];        /* RAM-only song overrides from SysEx */
    uint8_t arr_loaded, arr_slot;                     /* one RAM-only full arrangement at a time */
    uint16_t arr_ram_n;
    uint8_t arr_ram_dt[ARR_MAX], arr_ram_p[ARR_MAX], arr_ram_l[ARR_MAX], arr_ram_v[ARR_MAX], arr_ram_w[ARR_MAX];
    uint16_t arr_idx;                                 /* next event in the record's arrangement */
    uint8_t arr_tick, arr_last;                     /* position in sixteenths, last lead pitch (tests) */
    uint32_t frame;
    char msg[24];                      /* last announcement, drawn as an overlay */
    uint32_t msg_until;
    uint32_t midi_until;               /* when the MIDI mode's modal goes away */
} ui;

static void text_cat(char *d, const char *s) { while (*d) d++; while (*s) *d++ = *s++; *d = 0; }
static void int_text(int32_t v, char *b)
{
    char t[12]; int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do { t[n++] = (char)('0' + u % 10u); } while ((u /= 10u) && n < 11);
    if (v < 0) *b++ = '-';
    while (n) *b++ = t[--n];
    *b = 0;
}
/* Satan Mode's reversed spellings: the letters backwards ("SATAN MODE" ->
 * "EDOM NATAS") in the normal glyphs. d needs strlen(s) + 1 bytes. */
static void rev_str(const char *s, char *d)
{
    int32_t n = 0;
    while (s[n]) n++;
    while (n) *d++ = s[--n];
    *d = 0;
}
/* The spoken text for a state/page announcement. This goes to the reader
 * only: it is already on the screen as the page, so drawing it again as a
 * centred overlay would show it twice (the Jingle Bells / GRUMP MODE bug). */
static void sense_say(const char *a, const char *b)
{
    char t[64];
    t[0] = 0;
    if (a) text_cat(t, a);
    if (b && *b) { if (*t) text_cat(t, " "); text_cat(t, b); }
    if (t[0] && ann_on())
        ann_say(t, 0, ANN_NOW);
}

/* String equality without string.h (the device toolchain has no libc string
 * for app code): compare a few ASCII strings exactly. */
static int seq(const char *a, const char *b)
{
    if (a == b)
        return 1;
    if (!a || !b)
        return 0;
    while (*a && *b) {
        if (*a != *b)
            return 0;
        a++;
        b++;
    }
    return !*a && !*b;
}

void app_say(const char *a, const char *b)
{
    sense_say(a, b);
    /* Control feedback also needs a screen confirmation the page does not
     * already show (toggles, encoder turns, SAVED, SOUND changes). MODE is
     * excluded: mode_label() draws it on every screen, so an overlay would
     * show it twice. STAFF is excluded for the same reason: the sound page
     * shows `SELECT: STAFF ON/OFF`, and the overlay sits on its title.
     * MIDI is excluded too: the mode has a modal of its own (midi_modal),
     * which says it much louder than an overlay line.
     * State announcements above stay silent for the same reason. */
    if (seq(a, "SOUND") || seq(a, "SAVED") || seq(a, "SAVE FAILED")) {
        char t[64];
        t[0] = 0;
        if (a) text_cat(t, a);
        if (b && *b) { if (*t) text_cat(t, " "); text_cat(t, b); }
        if (t[0]) {
            uint32_t mi = 0;
            while (t[mi] && mi < sizeof ui.msg - 1u) { ui.msg[mi] = t[mi]; mi++; }
            ui.msg[mi] = 0;
            ui.msg_until = plat_ms() + 1300u;
        }
    } else {
        ui.msg_until = 0;
    }
    ui.redraw = 1;
}

/* The song is the carol's phrases concatenated; a level asks for a prefix
 * of it. The phrases are only how the data is stored. */
static uint8_t song_note_at(uint8_t carol, uint8_t idx)
{
    return ui.song_loaded & (1u << carol)
           ? ui.song_notes[carol][idx] : CAROLS[carol][idx / PHRASE_LEN][idx % PHRASE_LEN];
}
static uint8_t song_dur_at(uint8_t carol, uint8_t idx)
{
    return ui.song_loaded & (1u << carol) ? ui.song_dur[carol][idx] : CAROL_DUR[carol][idx];
}
static uint8_t song_note(uint8_t idx) { return song_note_at(ui.carol, idx); }
static uint8_t level_len(void)
{
    uint32_t len = (uint32_t)ui.level * NOTES_PER_LEVEL;
    return (uint8_t)(len > NSONG_NOTES ? NSONG_NOTES : len);
}
/* The ALGO tempo the EDIT page sets, applied to demo eighths and to the
 * LEVEL CLEAR flourish alike: 1x is the written speed. */
static uint32_t demo_ms(uint32_t ms)
{
    uint8_t tempo = set.grain < NTEMPO ? set.grain : TEMPO_1X;   /* old saves: 0 = 1x */
    if (tempo == TEMPO_125) ms = ms * 4u / 5u;
    else if (tempo == TEMPO_15) ms = ms * 2u / 3u;
    return ms;
}
/* How long demo note idx sounds before the next one: its CAROL_DUR eighths,
 * plus a breath after each 4-note phrase. */
static uint32_t song_dur_ms(uint8_t idx)
{
    uint32_t ms = demo_ms((uint32_t)song_dur_at(ui.carol, idx) * EIGHTH_MS);
    if (idx % PHRASE_LEN == PHRASE_LEN - 1u)
        ms += PHRASE_GAP_MS;
    return ms;
}
/* Melody velocity with a phrase contour: phrase starts accented, long
 * landings louder, final whole note loudest, slight fall within a phrase.
 * A deterministic jitter (~±4) humanizes identical repeated samples. */
static uint32_t song_vel(uint8_t idx)
{
    uint32_t v = 88u;
    uint32_t d = song_dur_at(ui.carol, idx);
    if (idx % PHRASE_LEN == 0u) v += 18u;
    if (d >= 4u) v += 10u;
    if (d >= 8u) v += 4u;
    v -= (idx % PHRASE_LEN) * 2u;
    v = (uint32_t)((int32_t)v + (int32_t)((idx * 37u) % 9u) - 4);
    if (v < 84u) v = 84u;
    if (v > 118u) v = 118u;
    return v;
}

/* Satan Mode plays the level backwards: the same prefix, end first. The
 * demo still walks listen_idx up, but each step sounds the prefix's mirrored
 * note, with that note's own duration, and your turn is judged against the
 * same mirrored note. The rhythm is the tune's, reversed. */
static uint32_t listen_pos(uint32_t idx)
{
    return ui.satan ? level_len() - 1u - idx : idx;
}
static uint32_t expect_pos(void)
{
    return ui.satan ? level_len() - 1u - ui.expect_idx : ui.expect_idx;
}

static int32_t sched_note = -1;          /* last game-triggered note, for its ring-out */

/* The staff's diary: note (a MIDI number on the 27 keys) in, as an entry.
 * The diatonic step above C4 places it on the treble staff; a black key's
 * step is its lower natural (F#3 draws on F3 with a sharp sign). A miss is
 * recorded too, in the crimson. len is the note's length in eighths (the
 * tune's own length, so the staff writes the rhythm). */
static void staff_note_add(int32_t note, uint8_t miss, uint8_t len)
{
    uint32_t i;
    int32_t oct, pc;
    static const int32_t DIA[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
    if (note < 53 || note > 53 + (int32_t)NKEYS - 1)
        return;
    oct = note / 12 - 1;
    pc = note - (oct + 1) * 12;
    for (i = 0; i + 1 < STAFF_N; i++)   /* drop the oldest, add at the end */
        ui.st[i] = ui.st[i + 1];
    {
        staff_ent_t *e = &ui.st[STAFF_N - 1];
        e->step = (int8_t)((oct - 4) * 7 + DIA[pc]);
        e->sharp = (uint8_t)(pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
        e->miss = miss ? 1u : 0u;
        e->start = ui.st_pos;
        e->len = len ? len : 1u;
        ui.st_pos = (uint8_t)(ui.st_pos + e->len);
    }
    if (ui.st_n < STAFF_N)
        ui.st_n++;
}

static void sched_on(int32_t note, uint8_t timbre, uint32_t vel)
{
    if (sched_note >= 0)
        voice_release(sched_note);       /* ring the previous note out, don't cut it */
    sched_note = note;
    voice_on(note, vel, timbre, 1);      /* held: sustain for the note's full length */
}
static void sched_off(void)
{
    if (sched_note >= 0) {
        voice_release(sched_note);       /* last demo note rings out into the next screen */
        sched_note = -1;
    }
}
/* The demo's own accompaniment: the other notes that start with this melody
 * note in the original MIDI, played softly behind the selected sound. YOUR
 * TURN gets none of them. */
static void sched_chords(uint8_t idx)
{
    uint8_t i, n = CHORD_N[ui.carol][idx], v, timbre;
    if (n > CHORD_MAX) n = CHORD_MAX;
    for (i = 0; i < n; i++) {
        uint8_t pitch = CHORD_P[ui.carol][idx][i];
        if (!pitch) continue;
        v = CHORD_V[ui.carol][idx][i];
        timbre = CHORD_L[ui.carol][idx][i] > 2u || i ? TIM_PAD : TIM_BACKBELL;
        voice_one_shot(pitch, v ? v / 3u + 12u : (i ? 26u : 30u), timbre);
    }
}

/* ---- the full arrangement behind Santa Clause ------------------------- */
/* Every note of the carol's MIDI, with its real tick, length, velocity and
 * voice. A SysEx override replaces one carol in RAM without a rebuild. */
static uint16_t arr_count(uint8_t c)
{
    return c == ui.arr_slot && ui.arr_loaded ? ui.arr_ram_n : ARR_N[c];
}
static uint8_t arr_get(uint8_t c, uint16_t i, const uint8_t *ram, const uint8_t *rom)
{
    return c == ui.arr_slot && ui.arr_loaded ? ram[i] : rom[i];
}
static uint32_t arr_wait(uint8_t c, uint8_t dt)
{
    /* the carol's own sixteenth, from its MIDI's opening tempo
     * (ARR_SIXTEENTH_MS): the record plays a sixteenth grid, so dots and
     * eighths survive it. The ALGO tempo the EDIT page sets is the song's
     * speed here too -- 1x is the written tempo, 1.25x and 1.5x ride the
     * same scale the demo uses. */
    uint32_t ms = (uint32_t)dt * ARR_SIXTEENTH_MS[c % ARR_NCAROLS];
    uint8_t tempo = set.grain < NTEMPO ? set.grain : TEMPO_1X;   /* old saves: 0 = 1x */
    if (tempo == TEMPO_125) ms = ms * 4u / 5u;
    else if (tempo == TEMPO_15) ms = ms * 2u / 3u;
    return ms ? ms : 20u;
}

/* K4's tempo in tenths: twice the level, floored at 4 -- 0.4x. The scale is
 * one continuous velocity curve now: level 0 is not a stop, it is the floor,
 * so the slow-to-reverse transition flips direction at the slowest real
 * speed instead of passing through a dead zone the player heard as muting. */
static uint32_t sc_tempo(int32_t sp)
{
    uint32_t m = (uint32_t)(sp < 0 ? -sp : sp) * 2u;
    return m < 4u ? 4u : m;
}

/* K4's tape factor onto the carol's sixteenth grid: tempo in tenths, so 10
 * leaves the waits as written, 20 halves them, 4 makes them two and a half
 * times as long and never beyond. Never under 2 ms, so a 2x chord does not
 * burst the frame loop. */
static uint32_t sc_wait(uint8_t c, uint8_t dt, uint32_t tempo)
{
    uint32_t ms = arr_wait(c, dt) * 10u / tempo;
    return ms < 2u ? 2u : ms;
}

/* ------------------------------------------------------ background carol --- */
/* A quiet, original arrangement of Silent Night on the menus, made
 * from tracks/silent-night.txt into bed_data.h. Four cursors walk the tune,
 * bass, chords and percussion in eighths; the loop restarts each time the game
 * comes back to a menu. Chords use the piano sample already in the
 * resource region; the bass and drums are small C synths. Bed notes use their
 * own tagged voices, so stopping the bed never cuts a game note. */
typedef struct {
    uint32_t idx;                        /* the next entry of its track */
    uint32_t next_at;                    /* when that entry sounds (ms) */
} bed_line_t;
static bed_line_t bed_tune, bed_bass, bed_chord, bed_perc;
static uint8_t bed_on;
static int bed_last_note = -1, bed_bass_note = -1;   /* for tests */
static int bed_chord_idx;                            /* for tests */
static uint32_t bed_hits, bed_wraps;                 /* percussion hits, loops */

static void bed_voice(int32_t note, uint32_t vel, uint8_t timbre, float hold, float gain)
{
    int i = voice_on(note, vel, timbre, 0);
    if (i >= 0) {
        voices[i].bed = 2;
        voices[i].bed_hold = hold;
        voices[i].bed_gain = gain;
        voices[i].arr_class = 2;         /* the bed gives way: it is the first voice stolen */
    }
}

static void bed_off(void)
{
    uint32_t i;
    if (!bed_on) return;
    bed_on = 0;
    for (i = 0; i < NVOICES; i++) {
        voice_t *vc = &voices[i];
        if (!vc->bed) continue;
        vc->bed = 1;                     /* still audible, but no longer a live bed note */
        if (vc->note >= 0) {
            vc->releasing = 1;
            vc->held = 0;
            vc->rel_age = vc->age - 0.72f;   /* a short fade, never a cut */
        }
    }
}

static void bed_start(uint32_t now)
{
    bed_tune.idx = 0; bed_tune.next_at = now;
    bed_bass.idx = 0; bed_bass.next_at = now;
    bed_chord.idx = 0; bed_chord.next_at = now;
    bed_perc.idx = 0; bed_perc.next_at = now;
    bed_on = 1;
    bed_cycle_at = now;
    bed_env = 0.0f; bed_env_target = 0.0f;   /* every return to a menu fades in */
    bed_last_note = -1; bed_bass_note = -1; bed_chord_idx = 0;
    bed_hits = 0; bed_wraps = 0;
}

static void bed_notes(bed_line_t *line, const uint8_t (*track)[2], uint32_t n,
                      uint8_t timbre, uint32_t vel, float gain, uint32_t now, uint8_t kind)
{
    uint32_t guard = 0;
    if (now > line->next_at + 2u * BED_STEP_MS)
        line->next_at = now;             /* a reboot or a long pause: resync, no burst */
    while (now >= line->next_at && guard++ < 32u) {
        uint32_t note = track[line->idx][0];
        uint32_t len = track[line->idx][1];
        if (note != BED_REST)
            bed_voice((int32_t)note, vel, timbre,
                      (float)(len * BED_STEP_MS) / 1000.0f * 0.82f, gain);   /* 18% gap */
        if (kind == 1u)
            bed_last_note = note == BED_REST ? 0 : (int)note;
        else if (kind == 2u)
            bed_bass_note = note == BED_REST ? 0 : (int)note;
        line->idx++;
        if (line->idx >= n) line->idx = 0;
        line->next_at += len * BED_STEP_MS;
    }
}

static void bed_chord_line(uint32_t now)
{
    uint32_t guard = 0, i;
    if (now > bed_chord.next_at + 2u * BED_STEP_MS)
        bed_chord.next_at = now;
    while (now >= bed_chord.next_at && guard++ < 16u) {
        uint32_t len = BED_CHORDS[bed_chord.idx][3];
        for (i = 0; i < 3u; i++)          /* a soft triad, stabbed at the bar's start */
            bed_voice(BED_CHORDS[bed_chord.idx][i], 4u, TIM_PIANO, 0.34f, 0.10f);
        bed_chord_idx = (int)bed_chord.idx;
        bed_chord.idx++;
        if (bed_chord.idx >= BED_CHORDS_N) bed_chord.idx = 0;
        bed_chord.next_at += len * BED_STEP_MS;
    }
}

static void bed_perc_line(uint32_t now)
{
    uint32_t guard = 0;
    if (now > bed_perc.next_at + 2u * BED_STEP_MS)
        bed_perc.next_at = now;
    while (now >= bed_perc.next_at && guard++ < 32u) {
        uint8_t kick = BED_KICK[bed_perc.idx], shaker = BED_SHAKER[bed_perc.idx];
        if (kick) { bed_voice(36, 8u + 2u * kick, TIM_KICK, 0.16f, 0.20f); bed_hits++; }
        if (shaker) { bed_voice(42, 5u + shaker, TIM_SHAKER, 0.10f, 0.60f); bed_hits++; }
        bed_perc.idx++;
        if (bed_perc.idx >= BED_STEPS) bed_perc.idx = 0;
        bed_perc.next_at += BED_STEP_MS;
    }
}

static void bed_update(uint32_t now)
{
    uint8_t want = amb_want;
    uint32_t loop_ms = BED_STEPS * BED_STEP_MS;
    uint32_t cycle_ms = loop_ms + BED_PAUSE_MS;
    uint32_t elapsed;
    if (want && snd_on) want = 0;        /* Santa's intro */
    if (!want) {
        bed_off();
        return;
    }
    if (!bed_on) bed_start(now);
    elapsed = now - bed_cycle_at;
    if (elapsed >= cycle_ms) {
        uint32_t cycles = elapsed / cycle_ms;
        bed_cycle_at += cycles * cycle_ms;
        elapsed -= cycles * cycle_ms;
        bed_wraps += cycles;
        /* a new cycle: same tune from the top, starting at the new fade-in */
        bed_tune.idx = 0; bed_tune.next_at = bed_cycle_at;
        bed_bass.idx = 0; bed_bass.next_at = bed_cycle_at;
        bed_chord.idx = 0; bed_chord.next_at = bed_cycle_at;
        bed_perc.idx = 0; bed_perc.next_at = bed_cycle_at;
    }
    if (elapsed >= loop_ms) {
        bed_env_target = 0.0f;           /* the rest: no new notes, and silence */
        return;
    }
    if (elapsed < BED_FADE_IN_MS)
        bed_env_target = (float)elapsed / (float)BED_FADE_IN_MS;
    else if (elapsed > loop_ms - BED_FADE_OUT_MS)
        bed_env_target = (float)(loop_ms - elapsed) / (float)BED_FADE_OUT_MS;
    else
        bed_env_target = 1.0f;
    bed_notes(&bed_tune, BED_TUNE, BED_TUNE_N, TIM_PIANO, 12u, 1.0f, now, 1);
    bed_notes(&bed_bass, BED_BASS, BED_BASS_N, TIM_BASS, 8u, 0.9f, now, 2);
    bed_chord_line(now);
    bed_perc_line(now);
}

/* --------------------------------------------------------- Santa Clause --- */
/* Santa Clause is the game's own song, played as written: every MIDI note at
 * its pitch, velocity and length, on the sampled piano. Nothing is added on
 * top -- the carol plays the MIDI, no band. The four carols are the record
 * selection; nothing here needs samples beyond the ones the game already
 * carries. */
static void sc_off(void)
{
    uint32_t v;
    if (!ui.sc_on) return;
    ui.sc_on = 0;
    for (v = 0; v < NVOICES; v++)        /* no held MIDI note survives PLAY */
        if (voices[v].off_at) voice_release_slot(v);
    sched_off();                         /* let the last demo note ring out */
    ui.carol = ui.sc_prev_carol;         /* the game keeps its own song choice */
}
static void sc_tick(uint32_t now)
{
    uint16_t n, i;
    uint8_t c, dt, w, pitch, vel, len;
    uint32_t v, ms;
    int slot;
    int32_t sp;
    uint32_t rate;
    int back;
    if (!ui.sc_on) return;
    for (v = 0; v < NVOICES; v++)        /* written note over: fade it, by slot */
        if (voices[v].off_at && now >= voices[v].off_at) voice_release_slot(v);
    sp = sc_speed_get(ui.sc_rec);
    back = sp < 0;                       /* the blue zone: the record runs backwards,
                                          * at the speed the level's size says */
    rate = sc_tempo(sp);                 /* tenths, floored at 0.5x: the tape drags and
                                          * flips, but never crawls to a near-stop */
    if (now < ui.sc_next_at) return;
    c = ui.carol;
    n = arr_count(c);
    if (!n) { ui.sc_next_at = now + 200u; return; }
    i = ui.arr_idx;
    /* Every note of the MIDI, on the piano it was written for: its own pitch,
     * velocity and written length. No class split, no fixed one-shot tail.
     * Forward, the gap ahead of the NEXT event is its own dt; backwards, the
     * gap behind the event just played is ITS dt — a chord's zero-dt members
     * then stay together, the way they fell forward. */
    for (;;) {
        w = arr_get(c, i, ui.arr_ram_w, ARR_W[c]);   /* kept for the harness only */
        pitch = arr_get(c, i, ui.arr_ram_p, ARR_P[c]);
        vel = arr_get(c, i, ui.arr_ram_v, ARR_V[c]);
        len = arr_get(c, i, ui.arr_ram_l, ARR_L[c]);
        slot = voice_on(pitch, vel, TIM_PIANO, 1);
        if (slot >= 0) {
            voices[slot].rel_scale = 0.3f;          /* a piano's short fade, not the game's 1.16 s */
            voices[slot].atk_scale = 5.0f;          /* ~6 ms: the clip's own strike, not a click */
            /* The MIDI's own dynamics, un-compressed, with the lead on top:
             * the game's curve (2 dB from pp to ff) flattens a performance
             * until the accompaniment sings the tune instead of the melody. */
            voices[slot].vel = 0.30f + 0.70f * (float)vel / 127.0f;
            voices[slot].vmix = w == 0u ? 0.75f : w == 2u ? 0.55f : 0.42f;
            ms = sc_wait(c, len ? len : 1u, rate);
            voices[slot].off_at = now + ms;
            if (back && voices[slot].s_data) {
                /* Stage D: put the tape head at the far end of this note's
                 * excerpt, so reading backwards lands the clip's strike,
                 * at sample 0, exactly when the note releases. The head
                 * follows the VOICE rate (K4's sqrt curve), not the
                 * scheduler's: ms real seconds consume rv*44.1 clip samples
                 * per millisecond of nominal step. */                voices[slot].s_rev = 1u;
                voices[slot].s_w = (float)ms * 0.001f;
                {
                    float rv = fm_sqrtf((float)rate / 10.0f);
                    uint32_t pos = (uint32_t)((float)ms * rv * 44.1f
                                              * (float)voices[slot].s_step / 65536.0f);
                    if (pos > voices[slot].s_len - 1u)
                        pos = voices[slot].s_len - 1u;
                    voices[slot].s_idx = pos;
                    voices[slot].s_frac = 0u;
                }
            } else if (voices[slot].s_data && rate < 10u && len > 1u) {
                /* A slowed, sustained note: the pitch-stretched clip runs out
                 * long before the stretched slot, and the note used to vanish
                 * into silence mid-phrase -- the "quieter and quieter, then
                 * gone" drag. Loop the clip's own decay tail instead: the
                 * note holds to its release, quiet but present, the way a
                 * finger on the tape keeps the sound alive. */
                voices[slot].s_loop = voices[slot].s_len / 2u;
            }
            voices[slot].arr_class = w;             /* lead notes are stolen last */
        }
#ifdef PLAT_HOST
        if (arr_trace_on)
            printf("ARRTRACE idx=%u p=%u w=%u v=%u l=%u slot=%d steal=%d sw=%u\n",
                   (unsigned)i, (unsigned)pitch, (unsigned)w, (unsigned)vel,
                   (unsigned)len, arr_trace_slot, (int)arr_trace_stolen, (unsigned)arr_trace_stolen_class);
#endif
        ui.arr_last = pitch;
        ui.sc_step = (uint8_t)((ui.sc_step + 1u) % NSONG_NOTES);
        if (back) {
            dt = arr_get(c, i, ui.arr_ram_dt, ARR_DT[c]);
            if (i == 0u) { i = (uint16_t)(n - 1u); ui.arr_tick = 0u; }   /* the loop joins where
                                                                          * forward ends: before
                                                                          * the first event */
            else i--;
            if (dt) { ui.arr_tick = (uint8_t)(ui.arr_tick + dt); break; }
            continue;                              /* same-time member of the chord above */
        }
        i++;
        if (i >= n) {
            i = 0; ui.arr_tick = 0u;
            dt = arr_get(c, i, ui.arr_ram_dt, ARR_DT[c]);
            break;
        }
        dt = arr_get(c, i, ui.arr_ram_dt, ARR_DT[c]);
        if (dt) { ui.arr_tick = (uint8_t)(ui.arr_tick + dt); break; }
    }
    ui.arr_idx = i;
    ui.sc_next_at = now + sc_wait(c, dt ? dt : 1u, rate);
    ui.redraw = 1;
}

static void start_listen(void)
{
    sched_off();                         /* a held demo note must not hum on under a restart */
    ui.state = ST_LISTEN;
    ui.listen_idx = 0;
    ui.listen_at = plat_ms() + 400u;
    ui.expect_idx = 0;
    ui.hits = 0; ui.misses = 0; ui.combo = 0;
    ui.perfect = 0; ui.new_best = 0; ui.flash_until = 0;
    ui.clear_idx = 8u;                     /* a success phrase never runs into the next turn */
    ui.key_good = 0;                       /* a new turn: any still-held key is judged again on its next press */
    ui.st_n = 0; ui.st_pos = 0;             /* the staff clears: the next entries are this turn's */
    ui.redraw = 1;
    app_say("LISTEN", CAROL_NAME[ui.carol]);
}

static void start_play(void)
{
    sched_off();                         /* the last listened-to note rings out, not under the retry screen */
    ui.state = ST_PLAY;
    ui.expect_idx = 0;
    ui.hits = 0; ui.misses = 0; ui.combo = 0;
    ui.perfect = 0; ui.new_best = 0; ui.flash_until = 0;
    ui.clear_idx = 8u;
    ui.frosty_melt = 0;                  /* a new turn: Frosty is whole again */
    ui.key_good = 0;                       /* a new turn: any still-held key is judged again on its next press */
    ui.st_n = 0; ui.st_pos = 0;            /* the staff clears: it writes the player's turn */
    ui.redraw = 1;
    app_say("YOUR TURN", "");
}

/* The second Grump sound: the jeer clip, or the kazoo riff when it is missing.
 * Satan Mode plays it backwards (snd_play_rev). */
static void grump_next(void)
{
    if (ui.satan)
        snd_play_rev(SND_CLIP_GRUMP);
    else
        snd_play_id(SND_CLIP_GRUMP);
    ui.grump_stage = 1;
    ui.grump_snd = snd_on;
    ui.grump_until = ui.grump_snd ? plat_ms() + (snd_len * 1000u / snd_rate) + 300u
                                 : plat_ms() + 2600u;
}

static void enter_grump(void)
{
    sched_off();
    ui.state = ST_GRUMP;
    ui.grumps++;                       /* the third visit is Satan Mode's trigger */
    ui.key_good = 0;                       /* leaving YOUR TURN: held judgements end with the turn */
    ui.listen_idx = 0;
    ui.listen_at = plat_ms() + 300u;
    snd_play_id(SND_CLIP_LOSE);          /* the lose sting plays first... */
    ui.grump_stage = 0;
    ui.grump_snd = snd_on;
    if (ui.grump_snd)   /* ...for about its own length, then the jeer (grump_next) */
        ui.grump_until = plat_ms() + (snd_len * 1000u / snd_rate) + 300u;
    else                /* no lose clip: straight to the jeer/kazoo */
        grump_next();
    ui.redraw = 1;
    app_say("GRUMP MODE", "TRY AGAIN");
}

/* Satan Mode: the third Grump visit in one song. The lose sting and the jeer
 * play backwards, then the level's demo plays backwards and you replay it
 * backwards. Clear the level and normal mode resumes at the same level
 * (finish_level). */
static void enter_satan(void)
{
    sched_off();
    ui.state = ST_SATAN;
    ui.satan = 1;
    ui.satan_at = ui.frame;              /* the devil's wave starts on entry, then he rests */
    ui.key_good = 0;
    ui.listen_idx = 0;
    ui.listen_at = plat_ms() + 300u;
    snd_play_rev(SND_CLIP_LOSE);         /* the lose sting backwards first... */
    ui.grump_stage = 0;
    ui.grump_snd = snd_on;
    if (ui.grump_snd)   /* ...for about its own length, then the jeer, backwards */
        ui.grump_until = plat_ms() + (snd_len * 1000u / snd_rate) + 300u;
    else
        grump_next();
    ui.redraw = 1;
    app_say("SATAN MODE", "PLAY IT BACKWARDS");
}

/* The confetti: pieces that fall over the scene. Every level clear gets a
 * burst, and a second wave follows it (the screen waits for PLAY, so the
 * celebration keeps going). Every third piece of a wave is a sparkle: a 3x3
 * plus that blinks down to a dot (conf_c's high bit says so, the low bits
 * are the colour). */
#define CONF_PIECES 40
#define CONF_WAVE   20                      /* the pieces of one wave */
#define CONF_SPARK  0x80u                   /* conf_c: this piece is a sparkle */
static void start_confetti(uint32_t wave)
{
    uint32_t i, k;
    for (i = 0; i < CONF_WAVE; i++) {
        k = i + wave * CONF_WAVE;
        ui.conf_x[k] = (float)((k * 67u + 13u) % 240u);
        ui.conf_y[k] = -20.0f + (float)((k * 31u) % 60u);
        ui.conf_vx[k] = ((float)((k * 17u) % 20u) - 10.0f) * 0.05f;
        ui.conf_vy[k] = 1.0f + (float)((k * 13u) % 20u) * 0.1f;
        ui.conf_c[k] = (uint8_t)(k % 5u) | (i % 3u == 0u ? CONF_SPARK : 0u);
        ui.conf_life[k] = 90;
    }
}

/* Santa's celebration: the recorded reward jingle, where the arpeggio was.
 * It is for the end of the song, not for every level: a level clear gets the
 * confetti and a short phrase from the carol instead. */
static void start_celebration(void)
{
    snd_play_id(SND_CLIP_REWARD);        /* the recorded reward jingle, where the arpeggio was */
    /* 255 = done: no procedural jingle over the clip; 0 = clip missing, fall back to the arpeggio */
    ui.jingle_idx = snd_on ? 255u : 0u;
    ui.jingle_at = plat_ms() + 150u;
}

static void finish_level(void)
{
    sched_off();                         /* the last note rings out into the celebration */
    ui.key_good = 0;                     /* leaving YOUR TURN: held judgements end with the turn */
    ui.frosty_melt = 0;                  /* the level is cleared: Frosty is whole again */
    uint32_t bonus = 250u;
    ui.score += bonus;
    if (ui.satan) {
        /* Satan Mode cleared: normal mode resumes at the same level, and
         * the Grump count starts over. The backwards level is worth double
         * the usual bonus — the Grump visits become something to aim for. */
        ui.score += bonus;
        ui.satan = 0;
        ui.grumps = 0;
        ui.redeemed_until = plat_ms() + 2500u;
        set_dirty = 1;
        start_listen();
        return;
    }
    ui.perfect = (uint8_t)(ui.hits == level_len() && ui.misses == 0u);
    if (ui.perfect)
        ui.score += 100u;                /* a clean turn: a little more than the notes */
    if (ui.score > set.best_score[ui.carol]) {
        set.best_score[ui.carol] = ui.score;
        if (ui.level > set.best_level[ui.carol]) set.best_level[ui.carol] = ui.level;
        ui.new_best = 1;
        set_dirty = 1;
    }
    set_dirty = 1;
    start_confetti(0);                   /* every level clear: the confetti */
    ui.conf_wave = 1;                    /* ... and a second wave, a beat later */
    ui.conf_at = plat_ms() + 700u;
    ui.wave_at = ui.frame;               /* Santa starts waving now (the LEVEL CLEAR screen) */
    if (ui.level >= NLEVELS) {
        start_celebration();             /* the song's end: Santa's jingle, once */
        ui.state = ST_SONGDONE;
        ui.songdone_at = plat_ms();
        ui.redraw = 1;
        app_say("SONG COMPLETE", CAROL_NAME[ui.carol]);
    } else {
        snd_stop();                      /* no clip under the success phrase */
        ui.clear_idx = 0;                /* the carol's hook, an octave up at fanfare speed */
        ui.clear_at = plat_ms() + 150u;
        ui.flash_until = plat_ms() + 2500u;
        ui.state = ST_RESULT;
        ui.redraw = 1;
        app_say("LEVEL", "CLEAR");
    }
}

static void next_level(void)
{
    if (ui.level < NLEVELS)
        ui.level++;
    start_listen();
}

static void next_song(void)
{
    ui.carol = (uint8_t)((ui.carol + 1) % NCAROLS);
    ui.level = 1;
    ui.satan = 0;                        /* a new song: the Grump count and Satan Mode start over */
    ui.grumps = 0;
    start_listen();
}

/* A note played: by a key, or by a phone or a computer over Bluetooth. The
 * judgement is the same either way; the caller sends the MIDI out the way
 * the note came (to USB and Bluetooth for a key, to USB alone for a note
 * that came in over Bluetooth). */
static void play_note(uint32_t k, uint32_t vel)
{
    int32_t note = 53 + (int32_t)k;
    if (ui.state != ST_PLAY) {
        ui.key_good &= ~(1u << k);                     /* no judgement outside YOUR TURN */
        voice_on(note, vel, snd_timbre(snd_id()), 1);   /* free play / sound pages: the selected sound */
        return;
    }
    uint32_t si = expect_pos();
    if (note == song_note((uint8_t)si)) {
        ui.key_good |= (1u << k);                      /* correct at press: green dot until release */
        voice_on(note, vel, snd_timbre(snd_id()), 1);   /* your turn: just the sound you picked */
        staff_note_add(note, 0, song_dur_at(ui.carol, si));   /* the correct head, in ink */
        ui.score += 100u + 25u * (ui.combo < 8u ? ui.combo : 8u);   /* a streak is worth more than a note */
        ui.combo++;
        ui.hits++;
        ui.expect_idx++;
        if (ui.expect_idx >= level_len())
            finish_level();
    } else {
        ui.key_good &= ~(1u << k);                     /* a miss at press: red dot until release */
        voice_on(note, vel, TIM_KAZOO, 1);
        staff_note_add(note, 1, 1);                    /* the miss: a crimson head, an eighth long */
        ui.misses++;
        ui.combo = 0;
        if (ui.frosty_melt < 2) ui.frosty_melt++;   /* he melts a step per miss */
        app_say("MISS", "");
        if (ui.misses >= 3) {
            if (ui.grumps >= 2)
                enter_satan();            /* the third Grump visit: Satan Mode instead */
            else
                enter_grump();
        }
    }
    ui.redraw = 1;
}

static void key_hit(uint32_t k)
{
    uint32_t vel = touch_vel((uint8_t)k);
    midi_note_on(53 + (int32_t)k, vel);
    play_note(k, vel);
}

/* ------------------------------------------------- the Bluetooth notes in --- */
/* The notes a phone or a computer sends over Bluetooth: they play on the
 * FM-1's synth, and in YOUR TURN they count as your turns, exactly as the
 * keys do. The queue is read in the main loop (input), so the voice and the
 * judgement happen together. */
static uint32_t ble_held;        /* the keys Bluetooth holds, a bit per key */
static uint32_t ble_notes;       /* the Bluetooth notes played (the tests read it) */
static uint8_t ble_up;           /* a computer is connected to the FM-1 */

/* The keys held, by a finger or by Bluetooth: a note either of them plays
 * is a note the player is holding. */
static uint32_t keys_held(void) { return ui.keys | ble_held; }

/* The Bluetooth keys stop sounding (the link went, or MIDI went to another
 * mode): the voices are released, so nothing hangs on, and the notes that
 * were echoed to USB end with them. */
static void ble_release(void)
{
    uint32_t hk;
    for (hk = 0; hk < NKEYS; hk++)
        if (ble_held & (1u << hk)) {
            midi_note_off_usb(53 + (int32_t)hk);
            voice_release(53 + (int32_t)hk);
        }
    ble_held = 0;
}

/* The link: a phone or a computer that connects to the FM-1. It is announced
 * when it comes up and when it goes; the notes it held are released when it
 * goes, so nothing stays sounding. */
static void ble_link_poll(void)
{
    uint8_t on = (uint8_t)(plat_ble_connected() ? 1u : 0u);
    if (on == ble_up)
        return;
    ble_up = on;
    if (on)
        app_say("BT", "CONNECTED");
    else {
        ble_release();
        app_say("BT", "DISCONNECTED");
    }
}

/* The notes that came in: a note on plays and counts, a note off lets it
 * go. A note outside the game's 27 keys sounds but is not judged. */
static void ble_in(void)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        int32_t note = (int32_t)d1;
        int32_t k = note - 53;
        uint8_t on = (uint8_t)((st & 0xF0u) == 0x90u && d2 != 0u);
        uint8_t off = (uint8_t)((st & 0xF0u) == 0x80u || ((st & 0xF0u) == 0x90u && d2 == 0u));
        if (port != PORT_BLE || !midi_in_on(midi_mode()))
            continue;                   /* the computer's link only; the queue still empties */
        if (!on && !off)
            continue;                   /* clock, controllers: not in this pass */
        if (on) {
            uint32_t vel = d2 ? d2 : 100u;
            ble_notes++;
            midi_note_on_usb(note, vel);            /* to USB only: it came from Bluetooth */
            if (k >= 0 && k < (int32_t)NKEYS) {
                ble_held |= 1u << k;
                play_note((uint32_t)k, vel);
            } else
                voice_on(note, vel, snd_timbre(snd_id()), 1);   /* outside the keys: it sounds, it is not judged */
        } else {
            if (k >= 0 && k < (int32_t)NKEYS) {
                ble_held &= ~(1u << k);
                if (!(ui.keys & (1u << k)))
                    ui.key_good &= ~(1u << k);       /* the dot goes with the key, unless a finger holds it too */
            }
            voice_release(note);
        }
    }
}

/* The badge: the QR code for a carol and a level. It comes from a screen
 * (from) the player can go back to with PLAY. */
static void show_badge(uint8_t from, uint8_t carol, uint8_t level)
{
    sched_off();                         /* a phrase's held note does not hold on under the badge */
    ui.qr_from = from;
    ui.qr_carol = carol;
    ui.qr_level = level;
    ui.state = ST_SCAN;
    ui.redraw = 1;
    app_say("PASS IT ON", CAROL_NAME[carol]);
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    if (snd_on && ((keys & ~ui.keys) || (btn & ~ui.btn)))
        snd_stop();                      /* any fresh press skips the intro clip */
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit))
            key_hit(k);
        else if (!(keys & bit) && (ui.keys & bit)) {
            if (!(ble_held & bit))
                ui.key_good &= ~bit;               /* the dot goes with the key, unless Bluetooth holds it too */
            voice_release(53 + (int32_t)k);
            midi_note_off(53 + (int32_t)k);
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        if (k == B_PLAY) {
            if (ui.state == ST_TITLE) { ui.level = 1; ui.satan = 0; ui.grumps = 0; start_listen(); }
            else if (ui.state == ST_LISTEN) start_play();
            else if (ui.state == ST_RESULT) next_level();
            else if (ui.state == ST_SONGDONE) show_badge(ST_SONGDONE, ui.carol, (uint8_t)NLEVELS);
            else if (ui.state == ST_GRUMP) start_play();
            else if (ui.state == ST_SATAN) start_listen();   /* skip the sounds: the reversed demo */
            else if (ui.state == ST_PLAY) start_listen();
            else if (ui.state == ST_SOUND) {
                ui.state = ST_TITLE; ui.redraw = 1; app_say(APP_NAME, "");
            } else if (ui.state == ST_SCAN) {
                if (ui.qr_from == ST_SONGDONE) {
                    next_song();                 /* the trophy of the song done: on to the next one */
                } else {
                    ui.state = ui.qr_from; ui.redraw = 1;
                    app_say(ui.qr_from == ST_TITLE ? APP_NAME : "", "");
                }
            } else if (ui.state == ST_SANTA) {
                if (ui.sc_on) { sc_off(); app_say("STOPPED", ""); }
                else {
                    sched_off();
                    ui.sc_prev_carol = ui.carol;
                    ui.carol = ui.sc_rec;
                    ui.sc_on = 1; ui.sc_step = 0; ui.sc_next_at = plat_ms() + 400u;
                    ui.arr_idx = 0; ui.arr_tick = 0;
                    app_say("PLAYING", CAROL_NAME[ui.carol]);
                }
                ui.redraw = 1;
            }
        } else if (k == B_EDIT) {
            sched_off();
            ui.satan = 0;                    /* leaving the game: Satan Mode ends with it */
            ui.state = ST_SOUND; ui.redraw = 1; app_say("SOUND", SND_NAME[snd_id()]);
        } else if (k == B_HOME) {
            sched_off();
            if (ui.state == ST_SANTA) ui.carol = ui.sc_prev_carol;
            sc_off();                        /* leaving Santa Clause lifts the needle */
            ui.satan = 0;                    /* HOME: Satan Mode ends; a fresh PLAY starts over */
            ui.frosty_melt = 0;              /* the turn is over: Frosty is whole again */
            ui.state = ST_TITLE; ui.redraw = 1; app_say(APP_NAME, "");
        } else if (k == B_REC) {
            if (ui.state == ST_PLAY || ui.state == ST_LISTEN)
                start_listen();            /* REC replays the level */
            else if (ui.state == ST_TITLE) { ui.level = 1; ui.satan = 0; ui.grumps = 0; start_listen(); }
        } else if (k == B_SAVE) {
            app_say(save_settings() ? "SAVED" : "SAVE FAILED", "");
        } else if (k == B_LFO) {
            /* LFO is otherwise unassigned: it shows the badge, the QR code that
             * opens the page on the phone. On the title it is the song's best
             * level, after a level the level just cleared. */
            if (ui.state == ST_TITLE || ui.state == ST_RESULT) {
                uint16_t lv = (ui.state == ST_TITLE) ? set.best_level[ui.carol] : ui.level;
                show_badge(ui.state, ui.carol, (uint8_t)(lv ? lv : 1u));
            }
        } else if (k == B_SEQ && ui.state == ST_TITLE) {
            sched_off();
            sc_off();
            ui.sc_prev_carol = ui.carol;
            ui.sc_rec = ui.carol;
            ui.state = ST_SANTA; ui.redraw = 1;
            app_say("SANTA CLAUSE", CAROL_NAME[ui.sc_rec]);
        } else if (k == B_GLO) {
            set.rsv[0] = (uint8_t)((set.rsv[0] + 1u) % NMODES);
            set_dirty = 1;
            app_say("MODE", MODE_NAME[play_mode()]);
        } else if (k == B_FX) {
            uint32_t hk;
            uint8_t mode = MIDI_NEXT[midi_mode()];
            /* The notes the app holds go off first, while the old mode still
             * sends them: a DAW must not be left with a note on. */
            for (hk = 0; hk < NKEYS; hk++)
                if (ui.keys & (1u << hk))
                    midi_note_off(53 + (int32_t)hk);
            if (midi_in_on(midi_mode()) && !midi_in_on(mode))
                ble_release();            /* leaving IN: the Bluetooth keys stop sounding */
            set.rsv[1] = mode;
            set_dirty = 1;
            ui.midi_until = plat_ms() + 2000u;   /* the mode's modal: two seconds, to read it */
            app_say("MIDI", MIDI_NAME[mode]);
        }
        /* The other unassigned panels (OCT etc.) do nothing: no accidental change. */
    }
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        ui.redraw = 1;
        if (ui.state == ST_TITLE && k == EN_SELECT) {
            ui.carol = (uint8_t)((ui.carol + e + NCAROLS) % NCAROLS);
            app_say(CAROL_NAME[ui.carol], "");
        } else if (ui.state == ST_SOUND && k == EN_SELECT) {
            set.staff = set.staff ? 0u : 1u;   /* the grown-ups' staff: any SELECT turn toggles it */
            set_dirty = 1;
            app_say("STAFF", set.staff ? "ON" : "OFF");
        } else if (ui.state == ST_SOUND && k == EN_PRESET) {
            int32_t n = (int32_t)set.snd + e;
            n = ((n % NSOUND) + NSOUND) % NSOUND;
            set.snd = (uint8_t)n; set_dirty = 1;
            app_say("SOUND", SND_NAME[snd_id()]);
        } else if (ui.state == ST_SOUND && k == EN_ALGO) {
            int32_t t = (int32_t)(set.grain < NTEMPO ? set.grain : TEMPO_1X) + e;
            t = ((t % NTEMPO) + NTEMPO) % NTEMPO;
            set.grain = (uint8_t)t; set_dirty = 1;
            app_say("TEMPO", TEMPO_NAME[set.grain]);
        } else if (ui.state == ST_SANTA) {
            if (k == EN_PRESET) {
                sc_off();
                ui.sc_rec = (uint8_t)((ui.sc_rec + e + NCAROLS) % NCAROLS);
                ui.carol = ui.sc_rec;
                ui.arr_idx = 0; ui.arr_tick = 0;
                app_say(CAROL_NAME[ui.sc_rec], "");
            } else if (k == EN_K1) sc_knob_turn(ui.sc_rec, 0u, e);
            else if (k == EN_K2) sc_knob_turn(ui.sc_rec, 1u, e);
            else if (k == EN_K3) sc_knob_turn(ui.sc_rec, 2u, e);
            else if (k == EN_K4) sc_speed_turn(ui.sc_rec, e);
        }
    }
    if (keys != ui.keys || btn != ui.btn)
        ui.redraw = 1;
    ui.keys = keys;
    ui.btn = btn;
    ble_link_poll();                     /* the Bluetooth link: it comes up, and it goes */
    ble_in();                            /* the notes it sent: they play, and in YOUR TURN they count */
    plat_glow(1);   /* the buttons' ambient glow is always on; the mode only changes guidance */
    {
        uint32_t led_keys = keys, mid_keys = 0;
        /* LED walkthrough: the sounding note's key blinks once per note —
         * on for the first 150 ms of its 450 ms slot, then off until the
         * next note. EASY and MEDIUM keep this; HARD has no guidance.
         * listen_idx points past the sounding note, hence -1. GRUMP's
         * replay follows the same rules as LISTEN. */
        if (play_mode() != MODE_HARD && ui.listen_idx > 0
            && (ui.state == ST_LISTEN || ui.state == ST_GRUMP || ui.state == ST_SATAN)
            && plat_ms() - ui.led_at < 150u) {
            int32_t nk = (int32_t)song_note((uint8_t)listen_pos(ui.listen_idx - 1)) - 53;
            if (nk >= 0 && nk < (int32_t)NKEYS)
                led_keys |= 1u << nk;
        }
        plat_leds(btn | (set_dirty ? 1u << B_SAVE : 0u), led_keys);
        /* EASY: the key to press next stays on at the mid level for the whole turn. */
        if (play_mode() == MODE_EASY && ui.state == ST_PLAY) {
            int32_t nk = (int32_t)song_note((uint8_t)expect_pos()) - 53;
            if (nk >= 0 && nk < (int32_t)NKEYS)
                mid_keys = 1u << nk;
        }
        plat_lights_mid(0, mid_keys);
    }
}

void app_input_only(void) { input(); }

static float ph_sin(uint32_t ph, float k);   /* defined with the sprites, below */

static void tick_game(void)
{
    uint32_t now = plat_ms();
    uint8_t ci, vi;
    int cs;
    if (ui.state == ST_LISTEN) {
        if (ui.listen_idx < level_len() && now >= ui.listen_at) {
            uint8_t played = (uint8_t)listen_pos(ui.listen_idx);
            int32_t note = song_note(played);
            sched_on(note, snd_timbre(snd_id()), song_vel(played));
            sched_chords(played);        /* the MIDI's chords back the demo, never your turn */
            staff_note_add(note, 0, song_dur_at(ui.carol, played));   /* the demo's note lands on the staff as it sounds */
            ui.led_at = now;
            ui.listen_idx++;
            ui.listen_at = now + song_dur_ms(played);
            ui.redraw = 1;
        } else if (ui.listen_idx >= level_len() && now >= ui.listen_at) {
            start_play();
        }
    } else if (ui.state == ST_PLAY) {
        /* no timeout: idling here does nothing. Only a wrong key counts as a
         * miss (key_hit); when it was a timed window, an untouched keyboard
         * looped PLAY -> GRUMP -> PLAY forever. */
    } else if (ui.state == ST_RESULT || ui.state == ST_SONGDONE) {
        static const uint8_t JINGLE[7] = {60, 64, 67, 72, 76, 79, 84};   /* C E G C E G C' (soft, low); fallback when the reward clip is missing */
        uint32_t i;
        if (ui.conf_wave == 1u && now >= ui.conf_at) {
            start_confetti(1);           /* the second wave, while the first still falls */
            ui.conf_wave = 0;
        }
        for (i = 0; i < CONF_PIECES; i++) {
            if (ui.conf_life[i]) {
                ui.conf_x[i] += ui.conf_vx[i] + ph_sin(ui.frame + i, 0.05f) * 0.3f;
                ui.conf_y[i] += ui.conf_vy[i];
                if (ui.conf_y[i] > 240.0f) { ui.conf_y[i] = -10.0f; ui.conf_x[i] = (float)((i * 53u + ui.frame) % 240u); }
                ui.conf_life[i]--;
            }
        }
        /* The level clear's own little flourish: the carol's HOOK -- Jingle
         * Bells' "jingle all the way" refrain, the other three their
         * opening notes -- as the score wrote it, on piano
         * with the few notes that sound under each, at the demo's tempo. */
        if (ui.state == ST_RESULT && ui.clear_idx < 8u && now >= ui.clear_at) {
            ci = ui.clear_idx;
            /* Brighter than the notes just played: the hook an octave up,
             * and the steps taken two-thirds as long -- a fanfare, not a
             * continuation of the turn. */
            sched_on(SONG_CLEAR_P[ui.carol][ci] + 12, TIM_PIANO, 100u);
            /* The chord's bell keeps time under the hook and then gets out
             * of the way: a quarter of the tail and half the voice, so it
             * is never the last thing you hear alone. (Left ringing, its
             * 1.2 s wobble ended the phrase on a thud, the deck's complaint.) */
            for (vi = 0; vi < SONG_CLEAR_N[ui.carol][ci]; vi++) {
                cs = voice_on(SONG_CLEAR_C[ui.carol][ci][vi] + 12, 24u, TIM_BACKBELL, 0);
                if (cs >= 0) {
                    voices[cs].rel_scale = 0.25f;
                    voice_release(SONG_CLEAR_C[ui.carol][ci][vi] + 12);
                }
            }
            ui.clear_at = now + demo_ms((uint32_t)SONG_CLEAR_L[ui.carol][ci] * EIGHTH_MS * 2u / 3u);
            ui.clear_idx++;
        }
        /* The hook's last note has no next note to ring it out: held, it
         * kept its voice until PLAY (and, on the bells that stand in when
         * the samples are missing, kept sounding). Its length over, it rings
         * out like the others. */
        if (ui.state == ST_RESULT && ui.clear_idx >= 8u && sched_note >= 0 && now >= ui.clear_at)
            sched_off();
        /* The song's end: Santa's jingle, or the arpeggio standing in for
         * the reward clip when this build has no recorded sounds. */
        if (ui.state == ST_SONGDONE) {
            if (ui.jingle_idx < 7u && now >= ui.jingle_at) {
                sched_on(JINGLE[ui.jingle_idx], TIM_PIANO, 100);   /* piano: the fallback when the reward clip is missing */
                ui.jingle_idx++;
                ui.jingle_at = now + 160u;
            } else if (ui.jingle_idx == 7u && now >= ui.jingle_at) {
                sched_off();
                ui.jingle_idx = 255u;
            }
        }
        if (ui.state == ST_SONGDONE && now >= ui.songdone_at + 4000u) {
            show_badge(ST_SONGDONE, ui.carol, (uint8_t)NLEVELS);   /* the celebration, then the trophy */
        }
    } else if (ui.state == ST_GRUMP || ui.state == ST_SATAN) {
        /* Satan Mode shares Grump's sound sequence (lose sting, then jeer) and
         * its kazoo replay when the clips are missing; only the direction is
         * the devil's — the clips and the replay run backwards — and where the
         * sounds end: Grump goes straight to the retry, Satan to the reversed
         * LISTEN, so you hear the level backwards before your turn. */
        if (ui.grump_snd) {
            if (now >= ui.grump_until) {
                if (ui.grump_stage == 0)
                    grump_next();        /* lose clip done: the jeer follows */
                else if (ui.satan)
                    start_listen();
                else
                    start_play();
            }
        } else if (ui.listen_idx < level_len() && now >= ui.listen_at) {
            uint8_t played = (uint8_t)listen_pos(ui.listen_idx);
            sched_on(song_note(played), TIM_KAZOO, song_vel(played));
            ui.led_at = now;                 /* the LED blink follows the GRUMP replay too */
            ui.listen_idx++;
            ui.listen_at = now + song_dur_ms(played);
            ui.redraw = 1;
        } else if (now >= ui.grump_until) {
            if (ui.satan)
                start_listen();
            else
                start_play();
        }
    }
}

static int draw_dy;
static int32_t ttext(int32_t x, int32_t y, const void *f, const char *str, uint16_t c)
{
    return cv_text(x, y - draw_dy, f, str, c);
}

/* --------------------------------------------------------------- sprites --- */
/* Procedural characters: filled circles / rects / lines, no bitmap assets.
 * phase is a frame counter (~60 fps); bob/wave come from it. */
static void rrect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { cv_rect(x, y - draw_dy, w, h, c); }
static void ln(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c) { cv_line(x0, y0 - draw_dy, x1, y1 - draw_dy, c); }
static void ball(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy;
    for (dy = -r; dy <= r; dy++) {
        int32_t half = (int32_t)fm_sqrtf((float)(r * r - dy * dy));
        rrect(cx - half, cy + dy, half * 2 + 1, 1, c);
    }
}
static float ph_sin(uint32_t ph, float k) { return fm_sinf((float)(ph % 628u) * 0.01f * k); }

static void draw_sprite(int32_t x, int32_t y, const uint8_t *px, const uint16_t *pal, int w, int h, int scale, int mirror)
{
    int32_t ry, rx;
    for (ry = 0; ry < h; ry++) {
        rx = 0;
        while (rx < w) {
            uint8_t v = px[ry * w + rx];
            if (v == 0) { rx++; continue; }
            int32_t rx0 = rx;
            while (rx < w && px[ry * w + rx] == v)
                rx++;
            /* mirrored: the run [rx0, rx) lands at the far end of the row */
            int32_t x0 = mirror ? x + (w - rx) * scale : x + rx0 * scale;
            rrect(x0, y + ry * scale, (rx - rx0) * scale, scale, pal[v]);
        }
    }
}
/* A wooden box frame (art/frame_*.png): wood bands with a bevel, darker
 * corner brackets, a snow cap along the top edge. 9-slice: the corners blit
 * as-is, the edges stretch, the interior is filled with C_BOX_IN. The frame
 * is 4 px, so text sits at x+8 / y+8 inside it. snow 0: no cap (the modals,
 * so they stay legible over the snow ground). The drift rolls like the snow
 * ground; its hill width, phase and fullness come from a hash of (x, y, w),
 * never the frame counter, so the snow is stable from frame to frame. */
/* The wood, its grain and bevel, the interior and the snow cap: the same
 * numbers as art/palette.py's WOOD/BOX_IN/SNOW entries (C_PANEL, the old
 * navy glass, stays for the QR screen's ink and the staff). */
#define C_WOOD      RGB(150, 92, 48)
#define C_WOOD_DARK RGB(96, 56, 28)
#define C_WOOD_LITE RGB(196, 134, 78)
#define C_BOX_IN    RGB(58, 36, 24)
#define C_SNOW_LITE RGB(240, 244, 252)
#define C_SNOW_SHADE RGB(176, 186, 220)
#define C_HEADER RGB(232, 136, 30)       /* the box headers' gold/orange */
#define C_HINT RGB(255, 200, 60)         /* the hint labels' gold */
#define FRAME_T 4                        /* the frame's thickness */
static uint32_t frame_hash(int32_t x, int32_t y, int32_t w)
{
    uint32_t h = (uint32_t)(x * 73856093) ^ (uint32_t)(y * 19349663) ^ (uint32_t)(w * 83492791);
    return h;
}
/* draw_sprite that stretches one edge tile over a run: the tile's rows (or
 * columns) are repeated to fill w x h. mirror mirrors the tile horizontally,
 * for the right-hand side edge. */
static void draw_sprite_stretch(int32_t x, int32_t y, int32_t w, int32_t h,
                                const uint8_t *px, const uint16_t *pal,
                                int tw, int th, int mirror)
{
    int32_t ry, rx;
    for (ry = 0; ry < h; ry++) {
        int32_t sy = ry % th;            /* the tile's row this output row repeats */
        for (rx = 0; rx < w; rx++) {
            int32_t sx = mirror ? (tw - 1 - (rx % tw)) : (rx % tw);
            uint8_t v = px[sy * tw + sx];
            if (v)
                rrect(x + rx, y + ry, 1, 1, pal[v]);
        }
    }
}
static void box_flames(int32_t x, int32_t y, int32_t w)
{
    /* Satan Mode's box caps: flames licking off the top edge where the snow
     * drift would sit (draw_frame passes snow=1; ui.satan redirects it here).
     * The tongues keep the drift's hill profile and hash, so a box's fire
     * keeps its shape from frame to frame and no two boxes burn alike; each
     * column's tip jitters with the frame count, which reads as flicker. */
    static const int8_t HILL[8] = {1, 2, 4, 6, 7, 6, 4, 2};
    int32_t cx;
    uint32_t hs = frame_hash(x, y, w);
    int32_t step = 3 + (int)((hs >> 8) & 1u);
    int32_t off = (int)((hs >> 10) % 8u);
    int32_t amp = 5 + (int)(hs % 2u);
    for (cx = x - 2; cx < x + w + 2; cx++) {
        uint32_t u = (uint32_t)((cx - x) / step + off);
        int32_t idx = (int)(u & 7u);
        int32_t j = (int)((ui.frame / 5u + (uint32_t)(cx * 29u)) & 3u) - 1;
        int32_t h = 2 + (amp - (int)((u >> 3) & 1u)) * HILL[idx] / 7 + j;
        int32_t yy;
        if (h < 1)
            h = 1;
        for (yy = 0; yy < h; yy++) {
            /* red tips, an orange body, the yellow core at the edge */
            uint16_t c = (yy >= h - 1u) ? RGB(255, 210, 60)
                       : (yy >= (h * 2u) / 3u) ? RGB(255, 120, 20)
                       : RGB(210, 40, 16);
            rrect(cx, y - 1 - yy, 1, 1, c);
        }
    }
}
static void draw_frame(int32_t x, int32_t y, int32_t w, int32_t h, int snow)
{
    int32_t iw = w - 2 * FRAME_T;        /* the interior's stretch width */
    int32_t ih = h - 2 * FRAME_T;
    /* interior first, so every band draws over it */
    rrect(x + FRAME_T, y + FRAME_T, iw, ih, C_BOX_IN);
    /* top and bottom edges, stretched horizontally */
    draw_sprite_stretch(x + 8, y, iw - 8, FRAME_T,
                        FRAME_TOP_PX, FRAME_TOP_PAL, FRAME_TOP_W, FRAME_TOP_H, 0);
    draw_sprite_stretch(x + 8, y + h - FRAME_T, iw - 8, FRAME_T,
                        FRAME_BOT_PX, FRAME_BOT_PAL, FRAME_BOT_W, FRAME_BOT_H, 0);
    /* side edges, stretched vertically; the right one mirrored */
    draw_sprite_stretch(x, y + 8, FRAME_T, ih - 8,
                        FRAME_SIDE_PX, FRAME_SIDE_PAL, FRAME_SIDE_W, FRAME_SIDE_H, 0);
    draw_sprite_stretch(x + w - FRAME_T, y + 8, FRAME_T, ih - 8,
                        FRAME_SIDE_PX, FRAME_SIDE_PAL, FRAME_SIDE_W, FRAME_SIDE_H, 1);
    /* the corners, blitted as-is */
    draw_sprite(x, y, FRAME_TL_PX, FRAME_TL_PAL, FRAME_TL_W, FRAME_TL_H, 1, 0);
    draw_sprite(x + w - 8, y, FRAME_TR_PX, FRAME_TR_PAL, FRAME_TR_W, FRAME_TR_H, 1, 0);
    draw_sprite(x, y + h - 8, FRAME_BL_PX, FRAME_BL_PAL, FRAME_BL_W, FRAME_BL_H, 1, 0);
    draw_sprite(x + w - 8, y + h - 8, FRAME_BR_PX, FRAME_BR_PAL, FRAME_BR_W, FRAME_BR_H, 1, 0);
    if (snow) {
        if (ui.satan) {
            box_flames(x, y, w);             /* the caps burn instead of drifting */
            return;
        }
        /* One connected drift lying on the top edge, rolling the way the
         * snow ground (snow_ground) rolls: the same hill profile, scaled to
         * the cap, so the top edge rises and falls a pixel at a time and the
         * snow never breaks into separate bumps. The hill's width, phase and
         * fullness come from a hash of (x, y, w) — every hill on a box
         * shares them, and every other hill sits a pixel shallower — so the
         * drift is stable from frame to frame and differs box to box. */
        static const int8_t HILL[8] = {1, 2, 4, 6, 7, 6, 4, 2};
        int32_t cx, yy;
        uint32_t hs = frame_hash(x, y, w);
        int32_t step = 3 + (int)((hs >> 8) & 1u);   /* a hill is 24 or 32 px */
        int32_t off = (int)((hs >> 10) % 8u);       /* hills don't crest on a corner */
        int32_t amp = 3 + (int)(hs % 2u);           /* the cap sits 1..5 px deep */
        for (cx = x - 2; cx < x + w + 2; cx++) {
            uint32_t ui = (uint32_t)((cx - x) / step + off);
            int32_t idx = (int)(ui & 7u);
            int32_t h = 1 + (amp - (int)((ui >> 3) & 1u)) * HILL[idx] / 7;
            for (yy = 0; yy < h; yy++)
                rrect(cx, y - yy, 1, 1, C_SNOW_LITE);
            if (idx == 5 && ((frame_hash((int32_t)ui, y, w) >> 5) & 1u))
                rrect(cx, y - h + 1, 1, 1, C_SNOW_SHADE);  /* the descent's shade */
        }
        /* the drips: snow that came off the cap and clings just past each
         * corner, rounding as it runs down the outside — both columns for
         * the first rows, then the outer column alone, tipping in shade.
         * The depths come from the same hash, so the two ends differ and no
         * two boxes drip alike. */
        int32_t dl = 3 + (int)((hs >> 12) % 3u);    /* the left drip: 3..5 px */
        int32_t dr = 3 + (int)((hs >> 14) % 3u);    /* the right drip: 3..5 px */
        for (yy = 0; yy < dl - 2; yy++)
            rrect(x - 2, y + 1 + yy, 2, 1, C_SNOW_LITE);
        rrect(x - 2, y + dl - 1, 1, 1, C_SNOW_LITE);       /* the outer column alone */
        rrect(x - 2, y + dl, 1, 1, C_SNOW_SHADE);          /* the tip's shade */
        for (yy = 0; yy < dr - 2; yy++)
            rrect(x + w, y + 1 + yy, 2, 1, C_SNOW_LITE);
        rrect(x + w + 1, y + dr - 1, 1, 1, C_SNOW_LITE);
        rrect(x + w + 1, y + dr, 1, 1, C_SNOW_SHADE);
    }
}

/* Santa Clause's knob meters: the track is the sprite (art/meter10.png,
 * art/meter16.png: steel rim, snow caps, a dark trough), and the level is
 * candy stripes painted into the trough. The trough sits at (+2,+2), 5 rows;
 * its shadow row and the snow dripping into it are never painted over.
 * Cells are cell_w wide. fill cells touch the boundary at cell `notch`,
 * growing toward dir (+1 right, -1 left); on the K4 meter the notch is the
 * normal-speed mark and fill grows outward from it. Cells with index at or
 * below cold_from wear the cold candy pair (K4's reverse zone); pass -1 for
 * a meter that is all warm. phase scrolls the stripes — a live meter moves
 * like the tape it drives; 0 keeps them still. */
static void candy_bar(const uint8_t *px, const uint16_t *pal, int32_t tw,
                      int32_t x0, int32_t y0, int32_t cell_w, int32_t notch,
                      int32_t fill, int32_t dir, int32_t cold_from,
                      int32_t phase)
{
    int32_t tx = x0 + 2, yy, x = 0, xa = 0, xb = 0;
    draw_sprite(x0, y0, px, pal, tw, METER10_H, 1, 0);   /* both tracks are 9 tall */
    if (fill <= 0)
        return;
    if (dir > 0) { xa = tx + notch * cell_w; xb = xa + fill * cell_w; }
    else         { xb = tx + notch * cell_w; xa = xb - fill * cell_w; }
    for (yy = 1; yy < 5; yy++) {         /* the trough's four paintable rows */
        int32_t py = y0 + 2 + yy, run;
        for (x = xa; x < xb; x += run) {
            int32_t ci = (x - tx) / cell_w;
            int cold = ci <= cold_from;
            int on = (((x - 2 * yy + phase) / 6) & 1) == 0;
            uint16_t c = cold ? (on ? RGB(54, 68, 138) : C_SNOW_SHADE)
                              : (on ? RGB(210, 40, 16) : C_SNOW_LITE);
            for (run = 1; x + run < xb; run++) {   /* coalesce the stripe run */
                int32_t cj = (x + run - tx) / cell_w;
                int on2 = (((x + run - 2 * yy + phase) / 6) & 1) == 0;
                if ((cj <= cold_from) != cold || on2 != on)
                    break;
            }
            rrect(x, py, run, 1, c);
        }
    }
}

static void frosty(int32_t x, int32_t yb, uint32_t ph)
{
    /* Two poses (standing / mid-step). He does one short step, then rests
     * standing still (no bob) for a pause. The pauses cycle 3.5, 4, 5, 5.5 s
     * (~60 fps: 210, 240, 300, 330 frames) so he isn't waving constantly.
     * Both frames share the same cell and ground line, so he stays planted.
     * Stateless in ph, so both draw passes in a frame agree. */
    static const uint16_t PAUSE[4] = {210u, 240u, 300u, 330u};
    const uint32_t WAVE = 28u;               /* 14 frames per pose, one step */
    uint32_t period = 0, p, frame = 0;
    int32_t bob = 0;
    uint8_t i;
    for (i = 0; i < 4u; i++)
        period += WAVE + PAUSE[i];
    p = ph % period;
    for (i = 0; i < 4u; i++) {
        if (p < WAVE) {
            frame = (p / 14u) % FROSTY_NFRAMES;
            bob = (int32_t)(ph_sin(ph, 0.7f) * 5.0f);
            break;
        }
        p -= WAVE;
        if (p < PAUSE[i])
            break;                           /* resting: frame 0, bob 0 */
        p -= PAUSE[i];
    }
    draw_sprite(x - FROSTY_W / 2, yb - FROSTY_H + bob,
                FROSTY_PX + frame * (uint32_t)(FROSTY_W * FROSTY_H),
                FROSTY_PAL, FROSTY_W, FROSTY_H, 1, 0);
}
/* The melting Frosty: the pose he takes as he misses. The first miss slumps
 * him (the hat tipped over his face), the second leaves him a puddle with his
 * hat and scarf lying in it. Both are drawn bottom-anchored on the same
 * ground line as his standing pose, so he melts in place instead of moving.
 * They sit a shade left of his standing x: the puddle is as wide as his cell
 * and its snow spreads to the edges, so at his own x the right-hand columns
 * would fall off the screen. The slump is narrower and needs no such room. */
static void frosty_melt_spr(int32_t x, int32_t yb)
{
    if (ui.frosty_melt >= 2) {
        draw_sprite(x - FROSTY_MELT2_W / 2, yb - FROSTY_MELT2_H,
                    FROSTY_MELT2_PX, FROSTY_MELT2_PAL,
                    FROSTY_MELT2_W, FROSTY_MELT2_H, 1, 0);
    } else {
        draw_sprite(x - FROSTY_MELT1_W / 2, yb - FROSTY_MELT1_H,
                    FROSTY_MELT1_PX, FROSTY_MELT1_PAL,
                    FROSTY_MELT1_W, FROSTY_MELT1_H, 1, 0);
    }
}
/* Santa's wave: the same rhythm as Frosty's (a wave, then a rest, the pauses
 * cycling), with two poses: the standing one and the one-arm wave
 * (santa1.png, santa2.png). Both frames share the same cell and ground
 * line, so he stays planted. */
static void santa_wave(int32_t x, int32_t yb, uint32_t ph)
{
    static const uint16_t PAUSE[4] = {210u, 240u, 300u, 330u};
    const uint32_t WAVE = 28u;               /* 14 frames per pose, one wave */
    uint32_t period = 0, p, frame = 0;
    int32_t bob = 0;
    uint8_t i;
    for (i = 0; i < 4u; i++)
        period += WAVE + PAUSE[i];
    p = ph % period;
    for (i = 0; i < 4u; i++) {
        if (p < WAVE) {
            frame = (p / 14u) % 2u;          /* 0: standing, 1: the wave */
            bob = (int32_t)(ph_sin(ph, 0.9f) * 4.0f);
            break;
        }
        p -= WAVE;
        if (p < PAUSE[i])
            break;                           /* resting: frame 0, bob 0 */
        p -= PAUSE[i];
    }
    draw_sprite(x - SANTA_W / 2, yb - SANTA_H + bob,
                SANTA_PX + frame * (uint32_t)(SANTA_W * SANTA_H),
                SANTA_PAL, SANTA_W, SANTA_H, 1, 0);
}
static void santa_spr(int32_t x, int32_t yb, uint32_t ph)
{
    /* 4-frame arm-raising wave, faster and bouncier for the celebration. All
     * frames share the same cell and ground line, so bottom-anchoring keeps
     * him planted. */
    int32_t bob = (int32_t)(ph_sin(ph, 2.0f) * 6.0f);
    uint32_t frame = (ph / 9u) % SANTA_NFRAMES;
    draw_sprite(x - SANTA_W / 2, yb - SANTA_H + bob,
                SANTA_PX + frame * (uint32_t)(SANTA_W * SANTA_H),
                SANTA_PAL, SANTA_W, SANTA_H, 1, 0);
}
static void grump_spr(int32_t x, int32_t yb, uint32_t ph)
{
    /* 4-frame walk cycle (~133 ms per pose at ~60 fps). All frames share the
     * same cell and ground line, so bottom-anchoring keeps him planted. */
    uint32_t frame = (ph / 8u) % GRUMP_NFRAMES;
    draw_sprite(x - GRUMP_W / 2, yb - GRUMP_H,
                GRUMP_PX + frame * (uint32_t)(GRUMP_W * GRUMP_H),
                GRUMP_PAL, GRUMP_W, GRUMP_H, 1, 0);
}
/* Satan Mode's devil keeps Frosty's time: one wave through his four poses
 * (14 frames each), then standing still through the same pauses (3.5, 4, 5,
 * 5.5 s) before the next wave. The wave starts on a moving pose and ends on
 * the standing one, so motion comes first and the last pose blends into the
 * rest. Callers pass frames since Satan Mode began, so the first thing seen
 * on entry is the wave, not the tail of a pause. All frames share the same
 * cell and ground line, so bottom-anchoring keeps him planted, and the
 * bounce lives in the art (frame 4 is the pose one pixel higher).
 * Stateless in ph, so both draw passes in a frame agree. */
static uint8_t devil_frame(uint32_t ph)
{
    static const uint16_t PAUSE[4] = {210u, 240u, 300u, 330u};
    const uint32_t WAVE = 56u;               /* 14 frames per pose, four poses */
    uint32_t period = 0, p;
    uint8_t i, frame = 0;
    for (i = 0; i < 4u; i++)
        period += WAVE + PAUSE[i];
    p = ph % period;
    for (i = 0; i < 4u; i++) {
        if (p < WAVE) {
            frame = (uint8_t)((p / 14u + 1u) % DEVIL_NFRAMES);
            break;
        }
        p -= WAVE;
        if (p < PAUSE[i])
            break;                           /* resting: frame 0 */
        p -= PAUSE[i];
    }
    return frame;
}
static void devil_spr(int32_t x, int32_t yb, uint32_t ph)
{
    uint8_t frame = devil_frame(ph);
    draw_sprite(x - DEVIL_W / 2, yb - DEVIL_H,
                DEVIL_PX + frame * (uint32_t)(DEVIL_W * DEVIL_H),
                DEVIL_PAL, DEVIL_W, DEVIL_H, 1, 0);
}
/* Satan Mode's colours, worn by anything that runs backwards too: the
 * record in reverse borrows the devil's whole look — hell's sky, ember
 * snow, the devil in Frosty's place — for exactly as long as the tape
 * runs leftward. One switch, because Satan Mode already was one. */
static int sc_hell(void)
{
    return ui.satan || ui.sc_flip;
}
static void snowfall(uint32_t ph)
{
    /* 24 flakes, two speeds, two sizes, drifting sideways; on every screen.
     * Satan Mode's are embers: drifting sparks instead of snow. */
    uint32_t i;
    for (i = 0; i < 24u; i++) {
        int32_t x = (int32_t)((i * 97u + ph / (i & 1u ? 1u : 2u)) % 240u);
        int32_t y = (int32_t)((i * 61u + ph * (i & 1u ? 1u : 2u)) % 240u);
        int32_t sz = (i % 3u) ? 1 : 2;
        uint16_t c = sc_hell() ? ((i % 4u) ? RGB(255, 120, 40) : RGB(255, 210, 90))
                              : ((i % 4u) ? C_GRAY : C_WHITE);
        rrect(x, y, sz, sz, c);
    }
}

/* The dusk sky the game sits in: ten bands from deep blue at the top to a
 * warm gold at the horizon, with the first stars out in the dark blue. The
 * palette is the same one the art (art/palette.py) is drawn in, so the
 * generated sprites sit in the sky rather than on it. Fixed in x and in the
 * stars' twinkle (ph), so both draw passes agree. */
#define SKY_BANDS 10
#define SKY_BAND 24
static const uint16_t SKY_COL[SKY_BANDS] = {
    RGB(14, 22, 56),   RGB(24, 36, 86),   RGB(38, 52, 116),  RGB(54, 68, 138),
    RGB(74, 84, 154),  RGB(100, 96, 162), RGB(128, 106, 160), RGB(156, 120, 154),
    RGB(184, 138, 148), RGB(212, 160, 140),
};
/* Satan Mode's sky: the same ten bands, dusk to inferno — deep purple-red at
 * the top to a hot gold at the horizon. The snowfall becomes embers to match. */
static const uint16_t HELL_COL[SKY_BANDS] = {
    RGB(30, 10, 44),   RGB(48, 12, 48),   RGB(70, 16, 48),   RGB(92, 22, 44),
    RGB(114, 30, 40),  RGB(138, 44, 36),  RGB(162, 60, 32),  RGB(186, 82, 30),
    RGB(210, 108, 34), RGB(232, 140, 44),
};
static void sky(uint32_t ph)
{
    const uint16_t *cols = sc_hell() ? HELL_COL : SKY_COL;
    uint32_t i;
    for (i = 0; i < SKY_BANDS; i++)
        rrect(0, (int32_t)i * SKY_BAND, 240, SKY_BAND, cols[i]);
    /* 18 stars in the top third, each on its own slow twinkle; Satan Mode
     * lifts them out as embers */
    for (i = 0; i < 18u; i++) {
        int32_t x = (int32_t)((i * 71u + 13u) % 236u);
        int32_t y = (int32_t)((i * 29u + 7u) % 70u);
        if (((ph / 90u) + i) % 5u == 0u)
            continue;                   /* the slow blink: off for a while */
        rrect(x, y, 1, 1, sc_hell() ? RGB(255, 170, 60) : C_WHITE);
    }
}

/* The far treeline: the firs on the ridge behind the snow, so the horizon is
 * not empty. The firs are sprites (art/pine.png, art/fir_small.png and
 * art/fir_tiny.png, from art/gen_art.py); the places are fixed, so both draw
 * passes agree. The firs that would stand behind the staff are left off:
 * staff_x is the x the staff's ink reaches (0 for none), so the staff is
 * written on the sky and not lost in the trees. */
#define PINE_COL RGB(26, 30, 66)
/* The wood on the ridge: three shapes in six sizes, some of them facing the
 * other way, so the treeline is a wood and not a row of twins. */
typedef struct {
    int16_t x;                           /* where it stands */
    int16_t w, h;                        /* its size */
    const uint8_t *px;                   /* its pixels */
    const uint16_t *pal;
    uint8_t mirror;                      /* 1: its lit side faces the other way */
} fir_t;
static const fir_t FIRS[] = {
    {  2, FIR_TINY_W,  FIR_TINY_H,  FIR_TINY_PX,  FIR_TINY_PAL,  0 },
    { 24, PINE_W,     PINE_H,     PINE_PX,     PINE_PAL,     1 },
    { 56, FIR_SMALL_W, FIR_SMALL_H, FIR_SMALL_PX, FIR_SMALL_PAL, 0 },
    { 82, FIR_TINY_W,  FIR_TINY_H,  FIR_TINY_PX,  FIR_TINY_PAL,  1 },
    {106, PINE_W,     PINE_H,     PINE_PX,     PINE_PAL,     0 },
    {138, FIR_SMALL_W, FIR_SMALL_H, FIR_SMALL_PX, FIR_SMALL_PAL, 1 },
    {166, FIR_TINY_W,  FIR_TINY_H,  FIR_TINY_PX,  FIR_TINY_PAL,  0 },
    {188, PINE_W,     PINE_H,     PINE_PX,     PINE_PAL,     1 },
};
static void treeline(int32_t surface, uint32_t ph, int32_t staff_x)
{
    /* the ridge: a dark band with a bumpy top, so it is not a ruler */
    static const int8_t RIDGE[8] = {0, 1, 2, 2, 1, 0, 0, 1};
    uint32_t i;
    (void)ph;
    for (i = 0; i < 40u; i++) {
        int32_t x = (int32_t)i * 6;
        int32_t top = surface - 8 + RIDGE[i % 8u];
        rrect(x, top, 6, surface + 8 - top, PINE_COL);
    }
    for (i = 0; i < sizeof FIRS / sizeof FIRS[0]; i++) {   /* the firs on it */
        const fir_t *f = &FIRS[i];
        if (f->x < staff_x)
            continue;                                   /* none behind the staff */
        draw_sprite(f->x, surface - 6 - f->h, f->px, f->pal, f->w, f->h, 1, f->mirror);
    }
}

/* Shallow snow ground under whoever is standing on this screen: mostly-white
 * drifts with a soft, gently rolling top edge (6 px columns whose height
 * changes by at most 2 px per column, so no sawtooth), and a few slow
 * twinkles. surface is the baseline top edge, a few px above the feet
 * (yb = surface + 6 in draw_content), so the character stands in it. The
 * ground fills to the bottom of the screen. Deterministic in x (and ph for
 * the twinkles), so both draw passes agree. */
static void snow_ground(int32_t surface, uint32_t ph)
{
    /* Rolling profile, one full hill per 48 px; neighbouring columns differ
     * by at most 2 px, which reads as soft drifts rather than a jagged edge. */
    static const int8_t HILL[8] = {1, 2, 4, 6, 7, 6, 4, 2};
    const uint16_t snow = RGB(238, 232, 238);
    int32_t x;
    uint32_t k;
    if (ui.satan) {
        /* the ash ground: charcoal where the snow would lie, a hot rim along
         * its top edge, lump highlights, and the white sparkles as embers */
        for (x = 0; x < 240; x += 6) {
            int32_t top = surface - HILL[(x / 6) % 8];
            rrect(x, top, 6, 240 - top, RGB(36, 28, 32));
            rrect(x, top, 6, 1, RGB(122, 42, 26));          /* the hot rim */
            if ((x / 6) % 3u == 1u)
                rrect(x + 2, top + 3, 2, 2, RGB(58, 46, 48));  /* a lump highlight */
        }
        for (k = 0; k < 8u; k++) {
            int32_t sx = (int32_t)((k * 47u + 9u) % 236u);
            int32_t sy = surface + 2 + (int32_t)((k * 3u) % 10u);
            if (((ph / 40u) + k) % 6u == 0u)
                rrect(sx, sy, 1, 1, (k % 2u) ? RGB(255, 120, 40) : RGB(255, 180, 60));
        }
        return;
    }
    {
        for (x = 0; x < 240; x += 6) {
            int32_t top = surface - HILL[(x / 6) % 8];
            rrect(x, top, 6, 240 - top, snow);
            rrect(x, top, 6, 1, C_WHITE);
        }
    }
    for (k = 0; k < 8u; k++) {
        int32_t sx = (int32_t)((k * 47u + 9u) % 236u);
        int32_t sy = surface + 2 + (int32_t)((k * 3u) % 10u);
        if (((ph / 40u) + k) % 6u == 0u)
            rrect(sx, sy, 1, 1, C_WHITE);
    }
}

/* A sparkle: a 3x3 plus that blinks down to a dot, the twinkle the sky's
 * stars use but quicker. ph is the piece's own phase, so the sparkles do
 * not pulse in unison. */
static void sparkle(int32_t x, int32_t y, uint32_t ph, uint16_t col)
{
    if ((ph / 5u) & 1u) {
        rrect(x - 1, y, 3, 1, col);
        rrect(x, y - 1, 1, 3, col);
    } else {
        rrect(x, y, 1, 1, col);
    }
}

static void draw_confetti(void)
{
    /* confetti over the scene, under the text */
    static const uint16_t CONF[5] = {0xF800u, 0x07E0u, 0xFFE0u, 0xFFFFu, 0x07FFu};
    uint32_t i;
    for (i = 0; i < CONF_PIECES; i++) {
        uint16_t col;
        int32_t x, y;
        if (!ui.conf_life[i])
            continue;
        col = CONF[ui.conf_c[i] & 7u];
        x = (int32_t)ui.conf_x[i];
        y = (int32_t)ui.conf_y[i];
        if (ui.conf_c[i] & CONF_SPARK)
            sparkle(x, y, ui.frame + i * 7u, col);
        else
            rrect(x, y, 3, 2, col);
    }
}

/* Battery: a lightbulb by the title whose glow reads at a glance —
 * red when low (0), orange at medium (1-2), green when high (3, or USB-powered).
 * plat_battery's four steps map to the glow's radius; the empty step still
 * shows a short red stub so low is visible, and -1 (not read yet) draws
 * the bare outline only. */
static void battery_meter(int32_t x, int32_t y)
{
    int32_t cx = x + 6, cy = y + 6;
    int raw = plat_battery(), lvl = raw;
    uint16_t col;
    if (lvl < 0)
        lvl = 0;
    if (lvl > 3)
        lvl = 3;                                    /* 4: USB-powered, treat as full */
    col = (lvl == 0) ? RGB(232, 76, 60) : (lvl <= 2) ? RGB(232, 136, 30) : RGB(80, 220, 120);
    ball(cx, cy, 6, C_GRAY);                        /* the bulb outline */
    ball(cx, cy, 4, C_BLACK);
    if (raw >= 0) {
        int32_t r = (lvl == 0) ? 1 : 2 + lvl;       /* the glow grows with the charge */
        ball(cx, cy, r, col);
    }
    rrect(cx - 3, cy + 6, 6, 1, C_GRAY);            /* the bulb base */
    rrect(cx - 3, cy + 8, 6, 1, C_GRAY);
    rrect(cx - 2, cy + 10, 4, 1, C_GRAY);
}

/* The panels (the boxes and the note modal) are wooden frames around a dark
 * chocolate interior, like a chalkboard on the snow (art/frame_*.png, drawn
 * by draw_frame). The wood colours (C_WOOD…) are defined with draw_frame;
 * the old navy C_PANEL stays only where the frame does not reach: the QR
 * screen's ink and the staff. */
#define C_PANEL RGB(10, 14, 38)
#define C_INK   RGB(10, 14, 38)      /* the ink the staff is written in: the same near-black */

/* The grown-ups' staff (toggled with SELECT on the SELECT SOUND page, kept
 * over power-off): a treble clef and five lines that write the notes the demo
 * and the player played, with their real values, in ink on the dusk sky
 * under the grid boxes and clear of Frosty and Santa (who stand from x=160
 * down). There is no panel behind it: the firs on the ridge step aside
 * instead (see treeline), so the ink is written on the sky.
 *
 * The staff is a bar of 4/4 (eight eighths) that scrolls: the notes stay
 * until a bar has passed and the oldest leaves at the left. A note has the
 * head (filled for an eighth or a quarter, hollow for a half or a whole), the
 * stem (up or down, from the head's other side), the flag of an eighth, the
 * dot of a dotted quarter or a dotted half, a sharp before a black key's
 * head, ledger lines under a note below the staff, and the bar lines every
 * eight eighths. The values are the carols' own lengths (CAROL_DUR, in
 * eighths): the demo's notes are the tune's, and your notes are the ones you
 * were asked to play.
 * Step s = diatonic steps above C4; the head row of s is:
 *   y(s) = 192 - (s - 2) * 3      (E4, the bottom line, at 192; 3 px a step) */
#define STAFF_X0 40                     /* the lines' left end, right of the clef */
#define STAFF_X1 152                    /* their right end */
#define STAFF_COL 14                    /* an eighth's width on the staff */
#define STAFF_COLS 8                   /* the eighths the staff shows: a bar of 4/4 */
#define STAFF_TOP 168                   /* the top line */
#define STAFF_LINE 6                    /* the lines' spacing */
#define STAFF_STEM 21                   /* the stem's length: three and a half spaces */
#define STAFF_CLEF_X 11                 /* the clef's corner: its coil sits on the G4 line */
#define STAFF_CLEF_Y 159

/* The staff's colours: it is written in ink on the dusk sky, with no panel
 * behind it, so the notes and the lines are the game's near-black and a miss
 * is a deep crimson (a bright red cannot read on the pink sky). */
#define C_STAFF C_INK                    /* the five lines and the ledger lines */
#define C_BAR C_INK                      /* the bar lines */
#define C_MISS RGB(120, 10, 30)          /* a miss: a deep crimson, so it reads on the sky */

static int32_t staff_y(int32_t step) { return 192 - (step - 2) * 3; }
/* the note head: an oval that leans to the right, in five rows (5, 7, 9, 7
 * and 5 pixels wide), filled for an eighth or a quarter, a ring for a half,
 * a wider ring for a whole */
static void staff_head(int32_t cx, int32_t cy, uint16_t c, int hollow, int whole)
{
    static const int8_t W[5] = {2, 3, 4, 3, 2};    /* the half width a row */
    static const int8_t S[5] = {1, 0, 0, 0, -1};   /* the lean: the row's shift */
    int32_t i;
    for (i = 0; i < 5; i++) {
        int32_t dy = i - 2;
        int32_t w = whole ? W[i] + 1 : W[i];
        int32_t x = cx - w + S[i];
        if (hollow) {
            if (i == 0 || i == 4)
                rrect(x, cy + dy, w * 2 + 1, 1, c);
            else {
                rrect(x, cy + dy, 1, 1, c);
                rrect(x + w * 2, cy + dy, 1, 1, c);
            }
        } else
            rrect(x, cy + dy, w * 2 + 1, 1, c);
    }
}
/* the sharp sign, four strokes: it stands before the head, in its own space */
static void staff_sharp(int32_t cx, int32_t cy, uint16_t c)
{
    ln(cx - 2, cy - 3, cx - 2, cy + 3, c);
    ln(cx + 1, cy - 4, cx + 1, cy + 2, c);
    ln(cx - 3, cy - 1, cx + 2, cy - 2, c);
    ln(cx - 3, cy + 1, cx + 2, cy, c);
}
/* the flag of an eighth, hanging off the stem's end: a curve that tapers */
static void staff_flag(int32_t sx, int32_t sy, int up, uint16_t c)
{
    if (up) {
        rrect(sx + 1, sy + 1, 2, 3, c);
        rrect(sx + 2, sy + 3, 3, 2, c);
        rrect(sx + 3, sy + 5, 2, 2, c);
    } else {
        rrect(sx - 3, sy - 4, 2, 3, c);
        rrect(sx - 4, sy - 6, 3, 2, c);
        rrect(sx - 5, sy - 8, 2, 2, c);
    }
}
static void draw_staff(void)
{
    uint32_t i;
    int32_t view = (int32_t)ui.st_pos - STAFF_COLS;   /* the bar's left end, in eighths */
    if (view < 0)
        view = 0;
    /* no panel behind the staff: it is written in ink on the dusk sky, and
     * the firs are kept clear of it (see treeline) */
    /* the clef (art/clef.png): the ink glyph, its coil on the G4 line */
    draw_sprite(STAFF_CLEF_X, STAFF_CLEF_Y, CLEF_PX, CLEF_PAL, CLEF_W, CLEF_H, 1, 0);
    for (i = 0; i < 5u; i++)                                   /* the five lines */
        ln(STAFF_X0, STAFF_TOP + (int32_t)i * STAFF_LINE, STAFF_X1, STAFF_TOP + (int32_t)i * STAFF_LINE, C_STAFF);
    for (i = 0; i < STAFF_COLS; i++) {                        /* the bar lines, every eight eighths */
        int32_t c = view + (int32_t)i;
        if (c % 8 == 0 && c > 0)
            ln(46 + (int32_t)i * STAFF_COL - 6, STAFF_TOP, 46 + (int32_t)i * STAFF_COL - 6,
               STAFF_TOP + 4 * STAFF_LINE, C_BAR);
    }
    for (i = 0; i < ui.st_n; i++) {
        staff_ent_t *e = &ui.st[STAFF_N - ui.st_n + i];   /* the entries fill from the tail: oldest first */
        int32_t col = (int32_t)e->start - view;
        int32_t cx, cy, s;
        uint16_t c = e->miss ? C_MISS : C_INK;
        if (col < 0 || col >= STAFF_COLS)
            continue;                                   /* its head has scrolled away */
        cx = 46 + col * STAFF_COL;
        cy = staff_y(e->step);
        if (e->step <= 0)                                      /* the ledger lines, one a line's row */
            for (s = 0; s >= e->step; s -= 2)
                ln(cx - 5, staff_y(s), cx + 5, staff_y(s), C_STAFF);
        if (e->sharp)
            staff_sharp(cx - 9, cy, c);
        staff_head(cx, cy, c, e->len >= 4, e->len >= 8);   /* hollow for a half or a whole */
        if (e->len != 8) {                               /* a whole note has no stem */
            int up = cy > 180;                          /* the middle line: the stem's side */
            if (up)
                rrect(cx + 5, cy - STAFF_STEM, 2, STAFF_STEM + 1, c);   /* up: beside the head's right */
            else
                rrect(cx - 6, cy, 2, STAFF_STEM + 1, c);               /* down: beside the head's left */
            if (e->len == 1 || e->len == 3)             /* the flag of an eighth */
                staff_flag(up ? cx + 5 : cx - 6, up ? cy - STAFF_STEM : cy + STAFF_STEM, up, c);
            if (e->len == 3 || e->len == 6) {           /* the dot of a dotted note */
                int32_t dy = (e->step % 2) ? 0 : -3;   /* on a line: the dot goes in the space above */
                rrect(cx + 7, cy + dy - 1, 2, 2, c);
            }
        }
    }
}

/* The play mode, on every screen but the title (the title shows the modes in
 * its PLAY MODE box instead), centered below the name. The width comes
 * from an off-canvas probe draw (cv_text returns the end x; nothing is
 * painted that far above the band), so no text is ever painted off-centre. */
static void mode_label(void)
{
    const char *s = MODE_NAME[play_mode()];
    int32_t w = ttext(0, -5000, &FONT_XS, s, C_WHITE);
    ttext((240 - w) / 2, 24, &FONT_XS, s, C_HI);
}

/* The held-key note modal, free-play/audition + YOUR TURN only (the sound
 * pages and ST_PLAY; not on the title/HOME screen): while keys are physically
 * held, a bordered panel shows them big (FONT_M) in side-by-side columns, the
 * name+octave on top and the MIDI number centred below it, e.g.
 *
 *     C4    E4
 *     60    64
 *
 * Derived from the live ui.keys bitmask each frame (and from the keys
 * Bluetooth holds, so a note sent from a phone shows here too), so it appears
 * on press and is gone the frame after release, with no timer or release
 * handler. Visual only: no ann_say, no words-file entry for the reader.
 * Truncated: only two columns are shown, so a third note and beyond show as
 * "+N" on the name line rather than wrapping. On YOUR TURN each column
 * carries a dot latched at press until release, at the name line's height:
 * green if that key was correct when pressed, red if it was a miss. */
static int note_modal_shown(void)      /* the modal's gate: sound pages + YOUR TURN, a key held,
                                         * and only with the staff off (the staff writes the
                                         * notes instead, so the two do not share the screen) */
{
    return (ui.state == ST_SOUND || ui.state == ST_PLAY) && keys_held() && !set.staff;
}
static const char *const NOTE_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
#define NOTE_SHOWN 2u                  /* columns shown; the rest become +N */
#define NOTE_PH 60                     /* modal height: two FONT_M lines (24 each) plus padding */
static void note_label(void)
{
    char names[NOTE_SHOWN][8], nums[NOTE_SHOWN][12];
    uint8_t good[NOTE_SHOWN];
    char extra[8];
    uint32_t k, held = 0, shown = 0, i;
    int32_t wn[NOTE_SHOWN], wu[NOTE_SHOWN], col[NOTE_SHOWN], total = 0, ew = 0, px, py, pw, cx;
    int player = (ui.state == ST_PLAY);
    if (!note_modal_shown())
        return;
    for (k = 0; k < NKEYS; k++) {
        int32_t note;
        char oct[2];
        if (!(keys_held() & (1u << k)))
            continue;
        held++;
        if (shown >= NOTE_SHOWN)
            continue;
        note = 53 + (int32_t)k;                 /* key 0 = F3 (MIDI 53) */
        names[shown][0] = 0;
        text_cat(names[shown], NOTE_NAME[(uint32_t)note % 12u]);
        oct[0] = (char)('0' + (note / 12 - 1));
        oct[1] = 0;
        text_cat(names[shown], oct);
        int_text(note, nums[shown]);
        good[shown] = (ui.key_good & (1u << k)) ? 1u : 0u;
        shown++;
    }
    if (!held || !shown)
        return;
    for (i = 0; i < shown; i++) {
        wn[i] = ttext(0, -5000, &FONT_M, names[i], C_WHITE);
        wu[i] = ttext(0, -5000, &FONT_M, nums[i], C_WHITE);
        col[i] = wn[i] > wu[i] ? wn[i] : wu[i]; /* the column is as wide as its wider line */
        total += col[i] + (player ? 14 : 0);    /* the dot + its gap on YOUR TURN */
        if (i)
            total += 16;
    }
    if (held > shown) {
        char num[12];
        int_text((int32_t)(held - shown), num);
        extra[0] = '+';
        extra[1] = 0;
        text_cat(extra, num);
        ew = ttext(0, -5000, &FONT_M, extra, C_WHITE);
        total += 16 + ew;
    }
    py = (240 - NOTE_PH) / 2;                   /* vertically centred on every screen */
    pw = total + 16;
    if (pw > 236)
        pw = 236;
    px = (240 - pw) / 2;
    draw_frame(px, py, pw, NOTE_PH, 0);          /* the modal frame, no snow: it sits on the snow ground */
    cx = px + 8;
    for (i = 0; i < shown; i++) {
        if (player) {
            ball(cx + 5, py + 16, 5, good[i] ? RGB(90, 255, 130) : RGB(255, 110, 110));
            cx += 14;
        }
        ttext(cx + (col[i] - wn[i]) / 2, py + 4, &FONT_M, names[i], C_WHITE);
        ttext(cx + (col[i] - wu[i]) / 2, py + 32, &FONT_M, nums[i], C_WHITE);
        cx += col[i] + 16;
    }
    if (held > shown)
        ttext(cx, py + 4, &FONT_M, extra, C_WHITE);
}

/* The MIDI mode's modal: FX shows it for two seconds, a panel like the held
 * notes', with "MIDI" over the mode (OUT, IN, BOTH, OFF). It is the loud
 * visual echo of the change; the mode itself lives in the lower-left corner
 * (midi_status). Visual only: the screen reader hears the mode from app_say. */
static int midi_modal_shown(void) { return plat_ms() < ui.midi_until; }
#define MIDI_MPH 60                      /* modal height: two FONT_M lines (24 each) plus padding */
static void midi_modal(void)
{
    const char *mode = MIDI_NAME[midi_mode()];
    int32_t w1, w2, w, pw, px, py;
    if (!midi_modal_shown())
        return;
    w1 = ttext(0, -5000, &FONT_M, "MIDI", C_WHITE);
    w2 = ttext(0, -5000, &FONT_M, mode, C_HI);
    w = w1 > w2 ? w1 : w2;
    pw = w + 16;
    py = (240 - MIDI_MPH) / 2;                   /* vertically centred, like the note modal */
    px = (240 - pw) / 2;
    draw_frame(px, py, pw, MIDI_MPH, 0);         /* the modal frame, no snow */
    ttext(px + (pw - w1) / 2, py + 4, &FONT_M, "MIDI", C_WHITE);
    ttext(px + (pw - w2) / 2, py + 32, &FONT_M, mode, C_HI);
}

/* The MIDI mode, always in the lower-left corner: blue on a white card lying
 * on the snow. The colour and the weight say whether a phone or a computer is
 * linked (the BLE tag's job, which is gone): bold blue while one is, dimmed
 * and plain while none is, so "IN" with nothing connected still says so.
 * The card is white because the snow's top edge rolls (snow_ground) and its
 * lower band is shaded, so the text cannot sit on pure white by itself.
 * Both faces are 16 px (FONT_S plain, FONT_B bold), so the card keeps its
 * height and only its width follows the bolder word. */
#if FM1B_BLE
#define C_MIDI     RGB(28, 62, 178)        /* the blue the mode is written in */
#define C_MIDI_DIM RGB(96, 112, 168)       /* dimmed: the mode is on, but nothing is linked */
static void midi_status(void)
{
    char t[16];
    int32_t w;
    const void *f = ble_up ? &FONT_B : &FONT_S;   /* bold while a device is linked */
    t[0] = 0;
    text_cat(t, "MIDI ");
    text_cat(t, MIDI_NAME[midi_mode()]);
    w = ttext(0, -5000, f, t, C_MIDI);
    rrect(4, 222, w + 8, 18, C_WHITE);             /* the card on the snow */
    ttext(8, 223, f, t, ble_up ? C_MIDI : C_MIDI_DIM);
}
#endif

/* ------------------------------------------------------------ the badge --- */
/* The badge is a QR code: the page on the phone, with the carol and the level
 * in the address, so the phone knows what was played. The codes themselves are
 * in qr_data.h (tools/gen_qr.py made them; one per carol and level). */
#define QR_PX 5                            /* a module, in pixels */
#define QR_QUIET 4                         /* the quiet zone, in modules */
#define QR_TOTAL ((QR_MODULES + 2 * QR_QUIET) * QR_PX)

static uint8_t qr_variant(void)
{
    return (uint8_t)(ui.qr_carol * QR_LEVELS + (ui.qr_level - 1u));
}

static void draw_qr(int32_t x0, int32_t y0, uint8_t variant)
{
    const uint8_t *bits = QR_BITS[variant];
    int32_t mx, my;
    for (my = 0; my < QR_MODULES; my++)
        for (mx = 0; mx < QR_MODULES; mx++) {
            uint32_t i = (uint32_t)(my * QR_MODULES + mx);
            if (bits[i >> 3] & (1u << (i & 7)))
                rrect(x0 + mx * QR_PX, y0 + my * QR_PX, QR_PX, QR_PX, C_PANEL);
        }
}

static void draw_scan(void)
{
    const uint16_t paper = RGB(250, 244, 232);
    char t[16];
    int32_t w;
    int32_t qx = (240 - QR_TOTAL) / 2 + QR_QUIET * QR_PX;   /* the first module */
    rrect(0, 0, 240, 240, paper);            /* the code must be dark on light */
    draw_qr(qx, QR_QUIET * QR_PX, qr_variant());
    if (ui.qr_from == ST_SONGDONE) {
        /* the trophy of a song done: the whole song, and on to the next one */
        w = ttext(0, -5000, &FONT_XS, "SONG COMPLETE", RGB(255, 200, 60));
        ttext((240 - w) / 2, 190, &FONT_XS, "SONG COMPLETE", RGB(255, 200, 60));
        w = ttext(0, -5000, &FONT_XS, CAROL_NAME[ui.qr_carol], C_PANEL);
        ttext((240 - w) / 2, 202, &FONT_XS, CAROL_NAME[ui.qr_carol], C_PANEL);
        w = ttext(0, -5000, &FONT_XS, "SCAN FOR YOUR BADGE", C_PANEL);
        ttext((240 - w) / 2, 214, &FONT_XS, "SCAN FOR YOUR BADGE", C_PANEL);
        w = ttext(0, -5000, &FONT_XS, "PLAY: NEXT SONG", C_GRAY);
        ttext((240 - w) / 2, 226, &FONT_XS, "PLAY: NEXT SONG", C_GRAY);
        return;
    }
    w = ttext(0, -5000, &FONT_XS, CAROL_NAME[ui.qr_carol], C_PANEL);
    ttext((240 - w) / 2, 190, &FONT_XS, CAROL_NAME[ui.qr_carol], C_PANEL);
    t[0] = 'L'; t[1] = 'E'; t[2] = 'V'; t[3] = 'E'; t[4] = 'L'; t[5] = ' ';
    t[6] = (char)('0' + (ui.qr_level / 10u));
    t[7] = (char)('0' + (ui.qr_level % 10u));
    t[8] = 0;
    w = ttext(0, -5000, &FONT_XS, t, C_PANEL);
    ttext((240 - w) / 2, 202, &FONT_XS, t, C_PANEL);
    w = ttext(0, -5000, &FONT_XS, "SCAN FOR YOUR BADGE", C_PANEL);
    ttext((240 - w) / 2, 214, &FONT_XS, "SCAN FOR YOUR BADGE", C_PANEL);
    w = ttext(0, -5000, &FONT_XS, "PLAY: BACK", C_GRAY);
    ttext((240 - w) / 2, 226, &FONT_XS, "PLAY: BACK", C_GRAY);
}

static void draw_content(void)
{
    char t[32];
    uint32_t now = plat_ms();
    int staff_here = set.staff && (ui.state == ST_LISTEN || ui.state == ST_PLAY || ui.state == ST_RESULT);
    (void)now;
    if (ui.state == ST_SCAN) {                 /* the badge: its own paper, no sky */
        draw_scan();
#if FM1B_BLE
        midi_status();                         /* the mode's card, on the paper */
#endif
        midi_modal();
        return;
    }
    sky(ui.frame);
    snowfall(ui.frame);
    treeline((ui.state == ST_GRUMP || ui.state == ST_SATAN) ? 206 : 228, ui.frame, staff_here ? STAFF_X1 : 0);
    snow_ground((ui.state == ST_GRUMP || ui.state == ST_SATAN) ? 206 : 228, ui.frame);
    if (ui.state == ST_TITLE) {                 /* the title name is centred, with the bulb beside it */
        int32_t w = ttext(0, -5000, &FONT_B, APP_NAME, C_WHITE);
        ttext((240 - w) / 2, 6, &FONT_B, APP_NAME, C_WHITE);
    } else {
        ttext(10, 8, &FONT_B, APP_NAME, C_WHITE);
    }
    battery_meter(210, 4);                 /* the lightbulb: on every game screen */
    if (ui.state != ST_TITLE)
        mode_label();
    if (plat_ms() < ui.msg_until && ui.msg[0]) {   /* the last announcement, briefly centered under the mode */
        int32_t w = ttext(0, -5000, &FONT_XS, ui.msg, C_WHITE);
        ttext((240 - w) / 2, 40, &FONT_XS, ui.msg, C_WHITE);
    }
    if (staff_here)
        draw_staff();                            /* written on the sky, under the characters */
    switch (ui.state) {
    case ST_TITLE: {
        uint32_t mi;
        /* PLAY MODE box: the modes as a list; GLO still cycles them, this
         * only shows which is picked (checked + highlighted). The box grows
         * downward to hold the GLO hint below the modes. */
        draw_frame(6, 32, 106, 104, 1);
        ttext(14, 38, &FONT_XS, "PLAY MODE", C_HEADER);
        for (mi = 0; mi < NMODES; mi++) {
            int32_t my = 54 + (int32_t)mi * 16;
            int cur = (mi == play_mode());
            rrect(14, my + 4, 9, 9, C_GRAY);                   /* the checkbox: +4 to centre on the label */
            rrect(15, my + 5, 7, 7, C_BOX_IN);
            if (cur)
                rrect(16, my + 6, 5, 5, RGB(255, 80, 80));   /* the picked mode marks itself with the SONG box's red */
            ttext(28, my + 2, &FONT_XS, MODE_NAME[mi], cur ? C_WHITE : C_GRAY);   /* +2: nudge the glyphs onto the 9px box */
        }
        ttext(14, 106, &FONT_XS, "PRESS GLO", C_HINT);
        ttext(14, 118, &FONT_XS, "TO CYCLE MODE", C_GRAY);
        /* SONG box: the carols as a list; SELECT still cycles them, the red
         * arrow marks the picked one (names match the saved record order).
         * It grows downward to hold the SELECT SONG hint below the list. */
        draw_frame(118, 32, 116, 106, 1);
        ttext(126, 38, &FONT_XS, "SONG:", C_HEADER);
        for (mi = 0; mi < NCAROLS; mi++) {
            int32_t sy = 52 + (int32_t)mi * 14;
            int cur = (mi == ui.carol);
            if (cur)
                ttext(122, sy, &FONT_XS, ">", RGB(255, 80, 80));
            ttext(132, sy, &FONT_XS, CAROL_NAME[mi], cur ? C_WHITE : C_GRAY);   /* 132: the longest name (O CHRISTMAS TREE) ends inside the box */
        }
        ttext(126, 108, &FONT_XS, "SELECT SONG", C_HINT);
        ttext(126, 120, &FONT_XS, "TURN SELECT", C_GRAY);
if ((ui.frame / 60u) & 1u)   /* blink ~1 Hz: on for a second, off for a second */
            ttext(10, 140, &FONT_S, "PRESS PLAY", RGB(120, 255, 140));
        /* SANTA CLAUSE card: the record player, and what SAVE keeps. */
        draw_frame(6, 162, 150, 70, 1);
        ttext(14, 170, &FONT_XS, "SANTA CLAUSE", C_HEADER);
        ttext(14, 186, &FONT_XS, "PRESS SEQ TO", C_WHITE);
        ttext(14, 198, &FONT_XS, "PLAY RECORDS", C_WHITE);
        ttext(14, 210, &FONT_XS, "SAVE: KEEP SCORE", C_GRAY);
        frosty(198, 234, ui.frame);       /* over the boxes, so he stands in front of the SONG box's corner */
        break;
    }
    case ST_LISTEN: {
        ttext(10, 40, &FONT_B, CAROL_NAME[ui.carol], C_WHITE);
        /* The listen info as a boxed grid like YOUR TURN: a spanning LISTEN...
         * header, then Note (demo progress) and the skip hint, split by a rule.
         * The divider sits left of centre so the Press hint fits its column. */
        draw_frame(10, 62, 220, 64, 1);
        {
            int32_t hw = ttext(0, -5000, &FONT_B, "LISTEN...", C_HEADER);
            ttext((240 - hw) / 2, 68, &FONT_B, "LISTEN...", C_HEADER);
        }
        rrect(16, 88, 208, 1, C_WOOD_DARK);         /* row rule under the header */
        rrect(100, 88, 1, 36, C_WOOD_DARK);         /* the column divider, under the header */
        char nt[12], of[12];
        int_text((int32_t)ui.listen_idx, nt);
        int_text((int32_t)level_len(), of);
        ttext(20, 94, &FONT_XS, "Note:", C_GRAY);
        ttext(64, 94, &FONT_XS, nt, C_WHITE);
        ttext(78, 94, &FONT_XS, "/", C_GRAY);     /* spaced: "Note: 1 / 3" */
        ttext(90, 94, &FONT_XS, of, C_WHITE);
        /* The Press hint, or the Satan clear's reward for a few seconds. */
        if (plat_ms() < ui.redeemed_until) {
            ttext(110, 94, &FONT_XS, "REDEEMED", C_HI);
            ttext(110, 108, &FONT_XS, "+500", RGB(120, 255, 140));
        } else {
            ttext(110, 94, &FONT_XS, "Press PLAY", C_WHITE);
            ttext(110, 108, &FONT_XS, "to skip", C_GRAY);
        }
        if (ui.satan)
            devil_spr(202, 234, ui.frame - ui.satan_at);    /* Satan Mode: the devil watches */
        else if (ui.frosty_melt)
            frosty_melt_spr(198, 234);         /* he melts as you miss */
        else
            frosty(202, 234, ui.frame);       /* top layer: over the box */
        break;
    }
    case ST_PLAY: {
        ttext(10, 40, &FONT_B, CAROL_NAME[ui.carol], C_WHITE);
        /* The turn stats as a boxed grid: a spanning YOUR TURN header, then
         * two rows of two columns (Note/Score, Combo/Misses), split by a rule. */
        draw_frame(10, 62, 220, 76, 1);
        {
            int32_t hw = ttext(0, -5000, &FONT_B, "YOUR TURN", C_HEADER);
            ttext((240 - hw) / 2, 68, &FONT_B, "YOUR TURN", C_HEADER);
        }
        rrect(16, 88, 208, 1, C_WOOD_DARK);         /* row rules */
        rrect(16, 112, 208, 1, C_WOOD_DARK);
        rrect(120, 88, 1, 48, C_WOOD_DARK);         /* the column divider, under the header */
        char nt[12], of[12];
        int_text((int32_t)ui.expect_idx, nt);
        int_text((int32_t)level_len(), of);
        ttext(20, 94, &FONT_XS, "Note:", C_GRAY);
        ttext(64, 94, &FONT_XS, nt, C_WHITE);
        ttext(78, 94, &FONT_XS, "/", C_GRAY);     /* spaced: "Note: 1 / 3" */
        ttext(90, 94, &FONT_XS, of, C_WHITE);
        int_text((int32_t)ui.score, t);
        ttext(130, 94, &FONT_XS, "Score:", C_GRAY);
        ttext(180, 94, &FONT_XS, t, C_WHITE);
        int_text((int32_t)ui.combo, t);
        ttext(20, 118, &FONT_XS, "Combo:", C_GRAY);
        ttext(72, 118, &FONT_XS, t, C_WHITE);
        int_text((int32_t)ui.misses, t);
        ttext(130, 118, &FONT_XS, "Misses:", C_GRAY);
        ttext(182, 118, &FONT_XS, t, C_HI);
        /* The repeat hint below the box: PLAY replays the level (via Listen).
         * With the staff on it moves under the staff (the strip takes its row). */
        if ((ui.frame / 60u) & 1u)   /* blink ~1 Hz: on for a second, off for a second */
            ttext(14, 144, &FONT_XS, "Press PLAY to Repeat", RGB(120, 255, 140));
        if (ui.satan)
            devil_spr(202, 234, ui.frame - ui.satan_at);    /* Satan Mode: the devil watches */
        else if (ui.frosty_melt)
            frosty_melt_spr(198, 234);         /* he melts as you miss */
        else
            frosty(202, 234, ui.frame);       /* top layer: over the box */
        break;
    }
    case ST_GRUMP: {
        grump_spr(120, 212, ui.frame);
        ttext(10, 40, &FONT_B, "GRUMP MODE", C_HI);
        ttext(10, 70, &FONT_XS, "HE JEERS. TRY AGAIN.", C_WHITE);
        ttext(10, 100, &FONT_XS, "PLAY: RETRY NOW", RGB(120, 255, 140));
        break;
    }
    case ST_SATAN: {
        char r[24];
        devil_spr(120, 212, ui.frame - ui.satan_at);
        rev_str("SATAN MODE", r);
        ttext(10, 40, &FONT_B, r, C_HI);
        rev_str("PLAY IT BACKWARDS", r);
        ttext(10, 70, &FONT_XS, r, C_WHITE);
        rev_str("PLAY: SKIP AHEAD", r);
        ttext(10, 100, &FONT_XS, r, RGB(120, 255, 140));
        break;
    }
    case ST_SONGDONE: {
        santa_spr(198, 234, ui.frame);        /* Santa celebrates: the wave */
        ttext(10, 40, &FONT_B, "SONG COMPLETE", C_HI);
        ttext(10, 64, &FONT_XS, CAROL_NAME[ui.carol], C_WHITE);
        int_text((int32_t)ui.score, t);
        ttext(10, 90, &FONT_XS, "SCORE", C_GRAY);
        ttext(70, 90, &FONT_XS, t, C_WHITE);
        ttext(10, 170, &FONT_XS, "PLAY: YOUR BADGE", C_GRAY);   /* then the trophy, the QR code */
        draw_confetti();                      /* the frontmost: the confetti falls over it all */
        break;
    }
    case ST_RESULT: {
        /* The clear stats as a boxed grid like YOUR TURN: a spanning LEVEL
         * CLEAR header, Score/Level in two columns, and the blinking PRESS
         * PLAY spanning a bottom row. Santa draws over the box. */
        draw_frame(10, 62, 220, 76, 1);
        {
            int32_t hw = ttext(0, -5000, &FONT_B, "LEVEL CLEAR", C_HEADER);
            ttext((240 - hw) / 2, 68, &FONT_B, "LEVEL CLEAR", C_HEADER);
        }
        rrect(16, 88, 208, 1, C_WOOD_DARK);         /* row rules */
        rrect(16, 112, 208, 1, C_WOOD_DARK);
        rrect(120, 88, 1, 24, C_WOOD_DARK);         /* the column divider, in the stats row only */
        int_text((int32_t)ui.score, t);
        ttext(20, 94, &FONT_XS, "Score:", C_GRAY);
        ttext(76, 94, &FONT_XS, t, C_WHITE);
        int_text((int32_t)ui.level, t);
        ttext(130, 94, &FONT_XS, "Level:", C_GRAY);
        ttext(182, 94, &FONT_XS, t, C_WHITE);
        if (plat_ms() < ui.flash_until && (ui.perfect || ui.new_best)) {
            char call[24];
            call[0] = 0;
            if (ui.perfect) text_cat(call, "PERFECT!");
            if (ui.new_best) {
                if (call[0]) text_cat(call, "  ");
                text_cat(call, "NEW BEST");
            }
            int32_t cw = ttext(0, -5000, &FONT_XS, call, RGB(255, 210, 60));
            ttext((240 - cw) / 2, 118, &FONT_XS, call, RGB(255, 210, 60));
        } else if ((ui.frame / 60u) & 1u) {        /* blink ~1 Hz, centered in the bottom row */
            int32_t pw2 = ttext(0, -5000, &FONT_XS, "PRESS PLAY", RGB(120, 255, 140));
            ttext((240 - pw2) / 2, 118, &FONT_XS, "PRESS PLAY", RGB(120, 255, 140));
        }
        santa_wave(198, 234, ui.frame - ui.wave_at);   /* over the box, waving */
        draw_confetti();                               /* the frontmost: the confetti falls over it all */
        break;
    }
    case ST_SOUND: {
        /* The hints are yellow, not grey: grey on the dusk sky is hard to read. */
        ttext(10, 40, &FONT_XS, "SELECT SOUND", RGB(255, 200, 60));
        draw_sprite(10, 58, SND_ICON[snd_id()].px, SND_ICON[snd_id()].pal,
                    SND_ICON[snd_id()].w, SND_ICON[snd_id()].h, 1, 0);
        ttext(32, 60, &FONT_B, SND_NAME[snd_id()], C_WHITE);
        ttext(10, 90, &FONT_XS, "PRESET: CHANGE", RGB(255, 200, 60));
        draw_sprite(10, 104, ICON_STAFF_PX, ICON_STAFF_PAL, 16, 16, 1, 0);
        ttext(32, 108, &FONT_XS, "SELECT: STAFF", RGB(255, 200, 60));   /* the state follows the hint's measured width */
        ttext(32 + ttext(0, -5000, &FONT_XS, "SELECT: STAFF", RGB(255, 200, 60)) + 4, 108,
              &FONT_XS, set.staff ? "ON" : "OFF", set.staff ? RGB(120, 255, 140) : RGB(255, 200, 60));
        ttext(10, 126, &FONT_XS, "ALGO: TEMPO", RGB(255, 200, 60));
        ttext(10 + ttext(0, -5000, &FONT_XS, "ALGO: TEMPO", RGB(255, 200, 60)) + 4, 126,
              &FONT_XS, TEMPO_NAME[set.grain < NTEMPO ? set.grain : TEMPO_1X], RGB(120, 255, 140));
        ttext(10, 144, &FONT_XS, "PLAY KEYS: AUDITION", RGB(255, 200, 60));
        ttext(10, 156, &FONT_XS, "PLAY: DONE  SAVE: KEEP", RGB(255, 200, 60));
        frosty(198, 234, ui.frame);       /* top layer: over the text */
        break;
    }
    case ST_SANTA: {
        draw_frame(10, 32, 220, 110, 1);
        {
            int32_t hw = ttext(0, -5000, &FONT_B, "SANTA CLAUSE", C_HEADER);
            ttext((240 - hw) / 2, 38, &FONT_B, "SANTA CLAUSE", C_HEADER);
        }
        ttext(18, 64, &FONT_S, CAROL_NAME[ui.sc_rec], C_WHITE);
        if (ui.song_loaded & (1u << ui.sc_rec))
            ttext(18, 76, &FONT_XS, "SONG EDITED", RGB(255, 200, 60));
        {
            uint8_t t = set.grain < NTEMPO ? set.grain : TEMPO_1X;
            ttext(158, 66, &FONT_XS, TEMPO_NAME[t], C_GRAY);
        }
        /* The knobs read as candy meters, not numbers: the stripes say how
         * far the knob is turned the way a record player's lights do. K4's
         * meter is different: it grows outward from the notch at normal
         * speed, right for fast, left for slow, and blue past the slow half
         * is the reverse zone (the tape stops there until the backwards
         * walk arrives — the ring-out is all you get). */
        ttext(18, 84, &FONT_XS, "K1 FILTER", C_GRAY);
        candy_bar(METER10_PX, METER10_PAL, METER10_W, 84, 82, 5, 0,
                  (int32_t)sc_knob_get(ui.sc_rec, 0u), 1, -1, 0);
        ttext(18, 95, &FONT_XS, "K2 WOBBLE", C_GRAY);
        candy_bar(METER10_PX, METER10_PAL, METER10_W, 84, 93, 5, 0,
                  (int32_t)sc_knob_get(ui.sc_rec, 1u), 1, -1, 0);
        ttext(18, 106, &FONT_XS, "K3 DUST", C_GRAY);
        candy_bar(METER10_PX, METER10_PAL, METER10_W, 84, 104, 5, 0,
                  (int32_t)sc_knob_get(ui.sc_rec, 2u), 1, -1, 0);
        {
            int32_t sp = sc_speed_get(ui.sc_rec);
            int32_t ph = 0;
            ttext(18, 117, &FONT_XS, "K4 SPEED", C_GRAY);
            if (ui.sc_on) {                   /* the stripes move like the tape:
                                                * the phase walks the pattern, so a
                                                * rising phase runs it leftward */
                ph = (int32_t)(((uint32_t)ui.frame * sc_tempo(sp) / 10u) % 12u);
                if (sp > 0)
                    ph = (12 - ph) % 12;       /* forward runs rightward, reverse leftward */
            }
            candy_bar(METER16_PX, METER16_PAL, METER16_W, 84, 115, 4, 10,
                      sp >= 5 ? sp - 5 : 5 - sp, sp >= 5 ? 1 : -1, 4, ph);
        }
        ttext(18, 127, &FONT_XS, ui.sc_on ? "PLAY: STOP" : "PLAY: START", RGB(120, 255, 140));
        ttext(110, 127, &FONT_XS, "PRESET: SONG", RGB(255, 200, 60));
        santa_spr(198, 234, ui.sc_step / 4u + ui.frame / 8u);   /* he waves with the record */
        if (ui.sc_flip)
            devil_spr(146, 234, ui.frame - ui.sc_flip_at);      /* backwards: the devil takes
                                                                 * Frosty's ground, his own
                                                                 * wave-then-rest cadence */
        else
            frosty(146, 234, ui.frame + ui.sc_step / 2u);      /* and Frosty bobs beside him */
        break;
    }
    default:
        break;
    }
    note_label();                               /* on top, over snow/frosty, so the held notes stay readable */
#if FM1B_BLE
    midi_status();                              /* the mode's card, in the lower-left corner */
#endif
    midi_modal();                               /* the mode's modal, over everything */
}

/* The worn television: while a record plays, the same three knobs that wear
 * the sound wear the picture. K2 bends each scanline, K1 softens the low
 * numbers and thins the high ones, K3 snows on it. All of it runs on the
 * finished canvas, so the game's own drawing code stays untouched and a
 * stopped player shows a clean screen. */
static uint32_t worn_seed = 0x2545F491u;
static void worn_screen(void)
{
    uint16_t row[240];
    uint32_t y, x, i;
    uint8_t k1, k2, k3;
    float t1, t2, t3;
    int32_t shift;
    if (ui.state != ST_SANTA || !ui.sc_on || cv_w > 240u)
        return;
    k1 = sc_knob_get(ui.sc_rec, 0u);
    k2 = sc_knob_get(ui.sc_rec, 1u);
    k3 = sc_knob_get(ui.sc_rec, 2u);
    if (k1 == 0u && k2 == 0u && k3 == 0u)
        return;
    t1 = (float)k1 / 10.0f;
    t2 = (float)k2 / 10.0f;
    t3 = (float)k3 / 10.0f;
    for (y = 0; y < cv_h; y++) {
        if (t2 > 0.0f) {
            /* a slow bend down the screen plus a little wave, no more than
             * three pixels either way at level 10 */
            shift = (int32_t)(6.0f * t2 * fm_sinf((float)y * 0.11f + (float)ui.frame * 0.05f)
                              + 1.6f * t2 * fm_sinf((float)y * 0.031f - (float)ui.frame * 0.017f));
            if ((y + ui.frame / 3u) % 37u == 0u)
                shift += (int32_t)(3.0f * t2);     /* a torn line now and then */
            for (x = 0; x < cv_w; x++)
                row[x] = cv_px[y * cv_w + ((x + shift + (int32_t)cv_w) % (int32_t)cv_w)];
            for (x = 0; x < cv_w; x++)
                cv_px[y * cv_w + x] = row[x];
        }
        if (t1 > 0.0f) {
            /* soften: blend with the pixel to the right; thin: pull away from
             * it, which brings out the edges. Strength is 0..4 eighths. */
            int32_t w = (int32_t)(8.0f * (t1 <= 0.5f ? t1 * 2.0f : (t1 - 0.5f) * 2.0f));
            for (x = 0; x < cv_w; x++)
                row[x] = cv_px[y * cv_w + x];
            for (x = 0; x < cv_w; x++) {
                uint16_t c = swap16(row[x]), n = swap16(row[x + 1u < cv_w ? x + 1u : x]);
                int32_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
                int32_t rn = (n >> 11) & 31, gn = (n >> 5) & 63, bn = n & 31;
                if (t1 <= 0.5f) {
                    r = (r * (8 - w) + rn * w) >> 3;
                    g = (g * (8 - w) + gn * w) >> 3;
                    b = (b * (8 - w) + bn * w) >> 3;
                } else {
                    r += (r - rn) * w / 4; g += (g - gn) * w / 4; b += (b - bn) * w / 4;
                    r = r < 0 ? 0 : r > 31 ? 31 : r;
                    g = g < 0 ? 0 : g > 63 ? 63 : g;
                    b = b < 0 ? 0 : b > 31 ? 31 : b;
                }
                cv_px[y * cv_w + x] = swap16((uint16_t)((r << 11) | (g << 5) | b));
            }
        }
    }
    if (t3 > 0.0f) {
        uint32_t n = (uint32_t)(140.0f * t3);
        for (i = 0; i < n; i++) {
            worn_seed = worn_seed * 1664525u + 1013904223u;
            x = (worn_seed >> 16) % cv_w;
            worn_seed = worn_seed * 1664525u + 1013904223u;
            y = (worn_seed >> 16) % cv_h;
            cv_px[y * cv_w + x] = swap16((i & 3u) ? RGB(190, 195, 210) : C_WHITE);
        }
    }
}

static void draw(void)
{
    draw_dy = 0;
    cv_begin(240, 144, C_BLACK);
    draw_content();
    worn_screen();
    cv_blit(0, 0);
    draw_dy = 144;
    cv_begin(240, 96, C_BLACK);
    draw_content();
    worn_screen();
    cv_blit(0, 144);
    draw_dy = 0;
}

/* The boot splash (before app_init, so nothing here may use ui or the
 * saved settings): the name on paper, Frosty in his wave pose (frame 1)
 * standing in the snow. Drawn in the same two bands as the game screen. */
static void splash_content(void)
{
    /* Frosty sits high, near the screen's centre (feet at 202, snow surface
     * 6 px above them), with the frosted banner clear above his hat. */
    sky(0);
    treeline(196, 0, 0);                             /* the splash: the whole treeline */
    snow_ground(196, 0);
    draw_sprite(120 - FROSTY_W / 2, 202 - FROSTY_H,
                FROSTY_PX + (uint32_t)(FROSTY_W * FROSTY_H),
                FROSTY_PAL, FROSTY_W, FROSTY_H, 1, 0);
    draw_sprite((240 - TITLE_W) / 2, 30, TITLE_PX, TITLE_PAL, TITLE_W, TITLE_H, 1, 0);
}

void app_splash(void)
{
    const uint16_t paper = RGB(250, 244, 232);
    lcd_fill(0, 0, 240, 240, paper);
    draw_dy = 0;
    cv_begin(240, 144, paper);
    splash_content();
    cv_blit(0, 0);
    draw_dy = 144;
    cv_begin(240, 96, paper);
    splash_content();
    cv_blit(0, 144);
    draw_dy = 0;
#ifndef PLAT_HOST
    fm1_delay_ms(1000);   /* hold the splash so it can be read; TIMER4 needs no interrupts */
#endif
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.state = ST_TITLE;
    ui.carol = 1; ui.level = 1; ui.score = 0;   /* the game starts on Deck the Halls */
    ui.keys = touch_keys();              /* held inputs at boot are not fresh presses */
    ui.btn = plat_buttons();
    ui.st_n = 0; ui.st_pos = 0;
    ui.sc_rec = ui.carol; ui.sc_prev_carol = ui.carol; ui.sc_on = 0; ui.sc_step = 0;
    ui.arr_idx = 0; ui.arr_tick = 0;
#ifdef PLAT_HOST
    arr_trace_on = getenv("FM1B_ARR_TRACE") != NULL;
#endif
    ui.redraw = 1;
    snd_play_id(SND_CLIP_INTRO);         /* Santa's intro voice, once at boot on the title screen */
    app_say(APP_NAME, "");
}

void app_frame(void)
{
    ui.frame++;
    ui.redraw = 1;                       /* sprites animate every frame */
    input();
    tick_game();
    /* The bed is the menus' music: the title, the sound page, and the badge
     * opened from the title. A game in progress has none -- coming back on
     * LEVEL CLEAR between levels, it was a distraction under the game.
     * Computed after input, so a state change silences it on this frame,
     * not the next. */
    amb_want = (uint8_t)(ui.state == ST_TITLE || ui.state == ST_SOUND
                         || (ui.state == ST_SCAN && ui.qr_from == ST_TITLE));
    bed_update(plat_ms());
    if (ui.state == ST_SANTA && ui.sc_on) sc_tick(plat_ms());
    else sc_off();
    sc_active = (uint8_t)(ui.state == ST_SANTA && ui.sc_on);
    sc_rec_now = ui.sc_rec;
    sc_filter = sc_knob_get(ui.sc_rec, 0u);
    sc_wobble = sc_knob_get(ui.sc_rec, 1u);
    sc_dust = sc_knob_get(ui.sc_rec, 2u);
    /* K4's tape factor for the audio: the square root of the floored tempo
     * (sc_tempo, tenths). The tempo never drops below 0.4x and the pitch
     * never below about a fifth -- the scale has no dead stop any more:
     * level 0 is the floor, and the slow-to-reverse transition is a
     * direction flip, not silence. A page that is not Santa Clause never
     * bends the game's own pitch. */
    {
        int32_t sp = sc_active ? sc_speed_get(ui.sc_rec) : 5;
        sc_tape = fm_sqrtf((float)sc_tempo(sp) / 10.0f);
        /* The devil's touch: on while the record really runs backwards, and
         * back to Christmas the moment it stops or turns forward. Stamping
         * the entrance frame gives the devil his wave-then-rest cadence,
         * the same one Satan Mode opens with. */
        if (sp < 0 && sc_active) {
            if (!ui.sc_flip)
                ui.sc_flip_at = ui.frame;
            ui.sc_flip = 1u;
        } else
            ui.sc_flip = 0u;
    }
    if (ann_on())
        ann_tick(plat_ms());
    if (ui.redraw) {
        ui.redraw = 0;
        draw();
    }
}

/* A frame from the computer: F0 7D 53 01 SLOT "notes N:L ... bass N:L ..." F7.
 * It replaces one carol in RAM only, so the emulator can audition an edited
 * text file without a rebuild; a reboot clears it. The device has no sender. */
static int sc_token(const uint8_t *p, uint32_t n, uint32_t *at, char *t)
{
    uint32_t k = 0;
    while (*at < n && p[*at] == ' ') (*at)++;
    while (*at < n && p[*at] != ' ' && k < 12u) t[k++] = (char)p[(*at)++];
    t[k] = 0;
    while (*at < n && p[*at] == ' ') (*at)++;
    return k != 0u;
}
static int sc_eq(const char *t, const char *word)
{
    while (*t && *word && *t == *word) { t++; word++; }
    return !*t && !*word;
}
static int sc_pair(const char *t, uint32_t *note, uint32_t *len)
{
    uint32_t i = 0, a = 0, b = 0, part = 0;
    while (t[i]) {
        if (t[i] == ':') { if (part) return 0; part = 1; i++; continue; }
        if (t[i] < '0' || t[i] > '9') return 0;
        if (part) b = b * 10u + (uint32_t)(t[i] - '0');
        else a = a * 10u + (uint32_t)(t[i] - '0');
        i++;
    }
    if (!part || a < 36u || a > 96u || b < 1u || b > 8u) return 0;
    *note = a; *len = b;
    return 1;
}
static int sc_hex(uint8_t c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
/* One arrangement event: DTPPLLVVW, two hex digits per field and a voice
 * digit (0 lead, 1 accompaniment, 2 bass). */
static int sc_arr_token(const char *t, uint8_t *dt, uint8_t *p, uint8_t *l, uint8_t *v, uint8_t *w)
{
    int k, val[4];
    for (k = 0; k < 8; k++) if (!t[k]) return 0;
    if (t[8] < '0' || t[8] > '2' || t[9]) return 0;
    for (k = 0; k < 4; k++) {
        val[k] = sc_hex((uint8_t)t[k * 2]) * 16 + sc_hex((uint8_t)t[k * 2 + 1]);
        if (val[k] < 0 || val[k] > 255) return 0;
    }
    *dt = (uint8_t)val[0]; *p = (uint8_t)val[1];
    *l = (uint8_t)val[2]; *v = (uint8_t)val[3]; *w = (uint8_t)(t[8] - '0');
    return 1;
}
int app_sysex(const uint8_t *p, uint32_t n)
{
    uint32_t at = 4u, note, len, nn = 0u, nb = 0u, part = 0u;
    char tok[16];
    uint8_t slot, op;
    if (n < 5u || p[0] != 0x7Du || p[1] != 0x53u) return 0;
    op = p[2];
    if (op != 0x01u && op != 0x02u) return 0;
    slot = p[3];
    if (slot >= SONG_N) return 1;
    if (op == 0x02u) {
        /* A full arrangement is too big for one 640-byte USB SysEx frame.
         * F0 7D 53 02 SLOT PART PARTS <up to 55 events> F7, in order. */
        uint16_t k, base;
        uint8_t part, parts;
        if (n < 7u) return 1;
        part = p[4]; parts = p[5];
        if (part >= parts || (uint32_t)part * ARR_CHUNK >= ARR_MAX) return 1;
        at = 6u; base = (uint16_t)(part * ARR_CHUNK); k = 0;
        while (at < n && sc_token(p, n, &at, tok)) {
            if (sc_eq(tok, "arr") || sc_eq(tok, "name")) continue;
            if (base + k >= ARR_MAX || !sc_arr_token(tok, &ui.arr_ram_dt[base + k],
                                                     &ui.arr_ram_p[base + k], &ui.arr_ram_l[base + k],
                                                     &ui.arr_ram_v[base + k], &ui.arr_ram_w[base + k])) return 1;
            k++;
        }
        if (!k || part + 1u != parts) return 1;   /* the last part completes the song */
        ui.arr_ram_n = (uint16_t)(base + k); ui.arr_slot = slot; ui.arr_loaded = 1;
        ui.arr_idx = 0; ui.arr_tick = 0;
        ui.song_loaded = (uint8_t)(ui.song_loaded | (1u << slot));
        ui.redraw = 1; app_say("SONG LOADED", "");
        return 1;
    }
    while (at < n && sc_token(p, n, &at, tok)) {
        if (sc_eq(tok, "name")) { part = 3u; continue; }   /* a song file's name line */
        if (part == 3u) {                                  /* skip its words until a field */
            if (sc_eq(tok, "notes")) part = 1u;
            else if (sc_eq(tok, "bass")) part = 2u;
            continue;
        }
        if (sc_eq(tok, "notes")) { part = 1u; continue; }
        if (sc_eq(tok, "bass")) { part = 2u; continue; }
        if (!sc_pair(tok, &note, &len)) return 1;
        if (part == 1u && nn < SONG_LEN) {
            ui.song_notes[slot][nn] = (uint8_t)note;
            ui.song_dur[slot][nn] = (uint8_t)len;
            nn++;
        } else if (part == 2u && nb < SONG_BASS_N) {
            ui.song_bass[slot][nb][0] = (uint8_t)note;
            ui.song_bass[slot][nb][1] = (uint8_t)len;
            nb++;
        }
    }
    if (nn != SONG_LEN || nb != SONG_BASS_N) return 1;
    ui.song_loaded = (uint8_t)(ui.song_loaded | (1u << slot));
    ui.redraw = 1;
    app_say("SONG LOADED", "");
    return 1;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "score")) *got = (int)ui.score;
    else if (!strcmp(what, "level")) *got = (int)ui.level;
    else if (!strcmp(what, "misses")) *got = (int)ui.misses;
    else if (!strcmp(what, "combo")) *got = (int)ui.combo;
    else if (!strcmp(what, "perfect")) *got = (int)ui.perfect;
    else if (!strcmp(what, "new_best")) *got = (int)ui.new_best;
    else if (!strcmp(what, "clear_note")) *got = (int)ui.clear_idx;
    else if (!strcmp(what, "redeemed")) *got = plat_ms() < ui.redeemed_until;
    else if (!strcmp(what, "backing")) {
        uint32_t i, n = 0;
        for (i = 0; i < NVOICES; i++)
            if (voices[i].note >= 0 && (voices[i].timbre == TIM_PAD || voices[i].timbre == TIM_BACKBELL)) n++;
        *got = (int)n;
    }
    else if (!strcmp(what, "backing_on")) {
        uint32_t i; *got = 0;
        for (i = 0; i < NVOICES; i++)
            if (voices[i].note >= 0 && (voices[i].timbre == TIM_PAD || voices[i].timbre == TIM_BACKBELL)) {
                *got = 1; break;
            }
    }
    else if (!strcmp(what, "chord_total")) {
        uint32_t c, i, n = 0;
        for (c = 0; c < CHORD_NCAROLS; c++)
            for (i = 0; i < CHORD_NSONG; i++) n += CHORD_N[c][i];
        *got = (int)n;
    }
    else if (!strcmp(what, "tempo")) *got = (int)(set.grain < NTEMPO ? set.grain : TEMPO_1X);
    else if (!strcmp(what, "ambient")) *got = (int)amb_want;
    else if (!strcmp(what, "sc_rec")) *got = (int)ui.sc_rec;
    else if (!strcmp(what, "sc_playing")) *got = (int)ui.sc_on;
    else if (!strcmp(what, "song_loaded")) *got = (int)ui.song_loaded;
    else if (!strcmp(what, "arr_n")) *got = (int)arr_count(ui.carol);
    else if (!strcmp(what, "arr_ram")) *got = (int)ui.arr_loaded;
    else if (!strcmp(what, "arr_idx")) *got = (int)ui.arr_idx;
    else if (!strcmp(what, "arr_note")) *got = (int)ui.arr_last;
    else if (!strcmp(what, "sat_peak")) *got = (int)(sc_sat_peak * 100.0f);
    else if (!strcmp(what, "sat_pm")) *got = sc_sat_tot ? (int)(sc_sat_over * 1000u / sc_sat_tot) : 0;
    else if (!strcmp(what, "sc_step")) *got = (int)ui.sc_step;
    else if (!strcmp(what, "sc_k1")) *got = (int)sc_knob_get(ui.sc_rec, 0u);
    else if (!strcmp(what, "sc_k2")) *got = (int)sc_knob_get(ui.sc_rec, 1u);
    else if (!strcmp(what, "sc_k3")) *got = (int)sc_knob_get(ui.sc_rec, 2u);
    else if (!strcmp(what, "sc_k4")) *got = (int)sc_speed_get(ui.sc_rec);   /* -5..10, 5 normal */
    else if (!strcmp(what, "sc_flip")) *got = (int)ui.sc_flip;              /* the devil's touch */
    else if (!strcmp(what, "rev_voices")) {   /* live notes reading their clip backwards */
        uint32_t i, n = 0;
        for (i = 0; i < NVOICES; i++)
            if (voices[i].note >= 0 && voices[i].s_rev) n++;
        *got = (int)n;
    }
    else if (!strcmp(what, "bed_note")) *got = bed_last_note;      /* -1 before the first note */
    else if (!strcmp(what, "bed_pos")) *got = bed_on ? (int)bed_tune.idx : -1;
    else if (!strcmp(what, "bed_wrap")) *got = (int)bed_wraps;
    else if (!strcmp(what, "bed_bass_note")) *got = bed_on ? bed_bass_note : -1;
    else if (!strcmp(what, "bed_chord")) *got = bed_on ? bed_chord_idx : -1;
    else if (!strcmp(what, "bed_hits")) *got = bed_on ? (int)bed_hits : -1;
    else if (!strcmp(what, "bed_env")) *got = (int)(bed_env_target * 1000.0f);
    else if (!strcmp(what, "bed_rest"))
        *got = bed_on && (plat_ms() - bed_cycle_at) >= BED_STEPS * BED_STEP_MS;
    else if (!strcmp(what, "bed_voices")) {
        uint32_t i, n = 0;
        for (i = 0; i < NVOICES; i++)
            if (voices[i].bed == 2u && voices[i].note >= 0) n++;
        *got = (int)n;
    }
    else if (!strcmp(what, "frosty")) *got = (int)ui.frosty_melt;   /* how far Frosty has melted */
    else if (!strcmp(what, "satan")) *got = (int)ui.satan;
    else if (!strcmp(what, "devil_frame"))
        *got = ui.satan ? (int)devil_frame(ui.frame - ui.satan_at) : -1;
    else if (!strcmp(what, "grumps")) *got = (int)ui.grumps;
    else if (!strcmp(what, "state")) *got = (int)ui.state;
    else if (!strcmp(what, "carol")) *got = (int)ui.carol;
    else if (!strcmp(what, "len")) *got = (int)level_len();
    else if (!strcmp(what, "snd")) *got = snd_on;
    else if (!strcmp(what, "slen")) *got = (int)snd_len;
    else if (!strcmp(what, "dirty")) *got = (int)set_dirty;
    else if (!strcmp(what, "mode")) *got = (int)play_mode();
    else if (!strcmp(what, "midi_on")) *got = (int)midi_out_on(midi_mode());
    else if (!strcmp(what, "midi_mode")) *got = (int)midi_mode();
    else if (!strcmp(what, "ble_held")) *got = (int)ble_held;
    else if (!strcmp(what, "ble_notes")) *got = (int)ble_notes;
    else if (!strcmp(what, "ble_link")) *got = (int)ble_up;
    else if (!strcmp(what, "snd_sel")) *got = (int)set.snd;
    else if (!strcmp(what, "staff")) *got = (int)set.staff;
    else if (!strcmp(what, "best")) *got = (int)set.best_score[0];   /* Jingle Bells' best (CCR4-upgrade test) */
    else if (!strcmp(what, "staff_n")) *got = (int)ui.st_n;
    else if (!strcmp(what, "staff_step")) {   /* the newest entry's staff step (diatonic above C4), -99 = none */
        *got = ui.st_n ? (int)ui.st[STAFF_N - 1].step : -99;
    }
    else if (!strcmp(what, "staff_sharp")) *got = ui.st_n ? (int)ui.st[STAFF_N - 1].sharp : -1;
    else if (!strcmp(what, "staff_len")) *got = ui.st_n ? (int)ui.st[STAFF_N - 1].len : -1;   /* the newest entry's length, in eighths */
    else if (!strcmp(what, "staff_pos")) *got = (int)ui.st_pos;   /* the eighth the staff is at */
    else if (!strcmp(what, "mid")) {     /* EASY's steady key in PLAY (else -1) */
        int32_t nk = -1;
        if (play_mode() == MODE_EASY && ui.state == ST_PLAY)
            nk = (int32_t)song_note((uint8_t)expect_pos()) - 53;
        *got = (int)nk;
    }
    else if (!strcmp(what, "note_modal")) *got = note_modal_shown();
    else if (!strcmp(what, "midi_modal")) *got = midi_modal_shown();
    else if (!strcmp(what, "qr_carol")) *got = (int)ui.qr_carol;
    else if (!strcmp(what, "qr_level")) *got = (int)ui.qr_level;
    else if (!strcmp(what, "qr_variant")) *got = (int)qr_variant();
    else if (!strcmp(what, "note")) {
        uint32_t i; *got = -1;
        /* a releasing voice is a fading tail (demo/bass ring-out), not a note */
        for (i = 0; i < NVOICES; i++)
            if (voices[i].note >= 0 && !voices[i].releasing && !voices[i].bed
                && voices[i].timbre != TIM_PAD && voices[i].timbre != TIM_BACKBELL
                && voices[i].timbre != TIM_BASS && voices[i].timbre != TIM_KICK
                && voices[i].timbre != TIM_SHAKER) {
                *got = (int)voices[i].note; break;
            }
    }
    else
        return 0;
    return 1;
}
#endif
