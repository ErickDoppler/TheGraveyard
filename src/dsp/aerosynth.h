/* aerosynth: the sound of a dieselpunk biplane - its engine, and the air it goes through - made as it is heard, from numbers. No samples, no files.
 *
 * A plain C interface. One thread calls aero_process (the audio thread); any thread may call aero_set, aero_cough and aero_get at any time: they are lock-free.
 * aero_create allocates everything; aero_process allocates nothing. What each number does: SOUND-README.md. */
#ifndef AEROSYNTH_H
#define AEROSYNTH_H

#ifdef __cplusplus
extern "C" {
#endif

#define AERO_VERSION 1

typedef struct aero_synth aero_synth;

typedef enum aero_param {
    /* the engine */
    AERO_THROTTLE = 0,          /* 0..1 */
    AERO_LOAD,                  /* 0..1: how hard the propeller pulls */
    AERO_MIXTURE_FAULT,         /* 0..1: a poor mixture: uneven firing, now and then a cough */
    AERO_MISFIRE_RATE,          /* 0..1: the share of firings that fail */
    AERO_SCIFI,                 /* 0..1: how much of the turbine and the exciter is in it (0.6) */
    /* the air */
    AERO_AIRSPEED,              /* 0..1 (1 is about 120 m/s) */
    AERO_OBSTACLE_PROXIMITY,    /* 0..1: 1 is touching */
    AERO_OBSTACLE_CLEARANCE,    /* 0..1: how far off that surface is: the length of its echo */
    AERO_OBSTACLE_SIDE,         /* -1..1: on which hand it is */
    AERO_CAVITY_SIZE,           /* 0..1: a hangar .. a canyon */
    AERO_REVERB_SEND,           /* 0..1 */
    /* the listener */
    AERO_DISTANCE,              /* 0 beside it .. 1 lost far off (the engine only) */
    AERO_PAN,                   /* -1..1 (the engine only) */
    AERO_ENGINE_GAIN,           /* 0..2 */
    AERO_WIND_GAIN,             /* 0..2 */
    AERO_MASTER_GAIN,           /* 0..2 */
    AERO_PARAM_COUNT,
    /* only to be read */
    AERO_RPM = 100,
    AERO_SPOOL                  /* the turbine, 0..1 */
} aero_param;

/* A new one, or NULL. sample_rate 22050..192000. The same seed gives the same sound. */
aero_synth* aero_create(float sample_rate, unsigned seed);
void aero_destroy(aero_synth* s);
/* Out of range is brought into it; not a number is ignored. */
void aero_set(aero_synth* s, int param, float value);
float aero_get(const aero_synth* s, int param);
/* A cough of the engine, with its backfires, at the next block. strength 0..1. */
void aero_cough(aero_synth* s, float strength);
/* At once where the parameters say, with no run up (for a cut). Call it on the audio thread, or before that has started. */
void aero_settle(aero_synth* s);
/* The next `frames` of it. Any number of frames. */
void aero_process(aero_synth* s, float* out_l, float* out_r, int frames);
/* The same, and the two layers dry beside it. Any of the first four may be NULL. */
void aero_process_stems(aero_synth* s, float* engine_l, float* engine_r, float* wind_l, float* wind_r, float* out_l, float* out_r, int frames);
/* What it has allocated, bytes. */
unsigned long aero_memory(const aero_synth* s);

#ifdef __cplusplus
}
#endif
#endif
