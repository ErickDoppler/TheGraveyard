/* biojet: the sound of a living flyer that goes by jets of its own breath, and of the air along its skin - made as it is heard, from numbers. No samples, no files.
 *
 * A plain C interface. One thread calls biojet_process (the audio thread); any thread may call biojet_set, biojet_chuff and biojet_get at any time: they are lock-free.
 * biojet_create allocates everything; biojet_process allocates nothing. What each number does: docs/BIOJET-README.md. */
#ifndef BIOJET_H
#define BIOJET_H

#ifdef __cplusplus
extern "C" {
#endif

#define BIOJET_VERSION 1

typedef struct biojet biojet;

typedef enum biojet_param {
    /* the creature */
    BIOJET_THRUST = 0,            /* 0..1: how hard it blows */
    BIOJET_MANTLE_PRESSURE,       /* 0..1: how full it holds itself; it follows slowly, as flesh does */
    BIOJET_EXERTION,              /* 0..1: at ease .. straining: warmer, breathier, a little unsteady */
    BIOJET_PULSE_RATE,            /* 0..1: 0 an even stream; then beats, 1.3 to 4.2 a second */
    /* the air */
    BIOJET_AIRSPEED,              /* 0..1 */
    BIOJET_OBSTACLE_PROXIMITY,    /* 0..1: 1 is touching */
    BIOJET_OBSTACLE_CLEARANCE,    /* 0..1: how much room is left beside it */
    BIOJET_CAVITY_SIZE,           /* 0..1: a hollow .. a huge shaft */
    BIOJET_REVERB_SEND,           /* 0..1 */
    /* the listener */
    BIOJET_DISTANCE,              /* 0 on its back .. 1 lost far off (the jets only) */
    BIOJET_PAN,                   /* -1..1 (the jets only) */
    BIOJET_JET_GAIN,              /* 0..2 */
    BIOJET_WIND_GAIN,             /* 0..2 */
    BIOJET_MASTER_GAIN,           /* 0..2 */
    BIOJET_COMFORT,               /* 0..1: how much of 2.5 - 7 kHz is held back (0.6) */
    BIOJET_PARAM_COUNT
} biojet_param;

/* A new one, or NULL. sample_rate 22050..192000. The same seed gives the same sound. */
biojet* biojet_create(float sample_rate, unsigned seed);
void biojet_destroy(biojet* s);
/* Out of range is brought into it; not a number is ignored. */
void biojet_set(biojet* s, int param, float value);
float biojet_get(const biojet* s, int param);
/* One soft beat of the jets, at the next block. strength 0..1. */
void biojet_chuff(biojet* s, float strength);
/* At once where the parameters say (for a cut). On the audio thread, or before that has started. */
void biojet_settle(biojet* s);
/* The next `frames` of it. Any number of frames. It comes 3 ms late: the limiter looks that far ahead. */
void biojet_process(biojet* s, float* out_l, float* out_r, int frames);
/* The same, and the two layers dry beside it. Any of the first four may be NULL. */
void biojet_process_stems(biojet* s, float* jet_l, float* jet_r, float* wind_l, float* wind_r, float* out_l, float* out_r, int frames);
/* What it has allocated, bytes. */
unsigned long biojet_memory(const biojet* s);

#ifdef __cplusplus
}
#endif
#endif
