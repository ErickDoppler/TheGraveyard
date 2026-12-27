/* ornithopter: the sound of a great flyer that beats four wings - made as it is heard, from numbers. No samples, no files.
 *
 * A plain C interface. One thread calls orni_process (the audio thread); any thread may call orni_set, orni_sync and orni_get at any time: they are lock-free.
 * orni_create allocates everything; orni_process allocates nothing. What each number does: docs/ORNITHOPTER-README.md. */
#ifndef ORNITHOPTER_H
#define ORNITHOPTER_H

#ifdef __cplusplus
extern "C" {
#endif

#define ORNI_VERSION 1

typedef struct orni orni;

typedef enum orni_param {
    /* the wings */
    ORNI_FLAP_RATE = 0,         /* 0..1: 6 to 18 beats a second */
    ORNI_COLLECTIVE_PITCH,      /* 0..1: how hard the blades bite: the thump's weight, the machinery's load */
    ORNI_THROTTLE,              /* 0..1: what the machinery gives */
    ORNI_AIRSPEED,              /* 0..1 */
    ORNI_GLIDE_BLEND,           /* 0..1: beating .. held still, and sailing */
    ORNI_PHASE_OFFSET,          /* 0..1 of a beat: the hind pair behind the fore pair; 0 together */
    /* the place */
    ORNI_OBSTACLE_PROXIMITY,    /* 0..1: 1 is touching */
    ORNI_OBSTACLE_CLEARANCE,    /* 0..1: how much room is left */
    ORNI_CAVITY_SIZE,           /* 0..1: a hangar .. a canyon */
    ORNI_REVERB_SEND,           /* 0..1 */
    /* the listener */
    ORNI_DISTANCE,              /* 0 at the stick .. 1 lost far off (wings and machinery only) */
    ORNI_PAN,                   /* -1..1 (the same) */
    ORNI_WING_GAIN,             /* 0..2 */
    ORNI_ACTUATION_GAIN,        /* 0..2 */
    ORNI_WIND_GAIN,             /* 0..2 */
    ORNI_MASTER_GAIN,           /* 0..2 */
    ORNI_COMFORT,               /* 0..1: how much of 2.5 - 7 kHz is held back (0.55) */
    ORNI_PARAM_COUNT
} orni_param;

/* A new one, or NULL. sample_rate 22050..192000. The same seed gives the same sound. */
orni* orni_create(float sample_rate, unsigned seed);
void orni_destroy(orni* s);
/* Out of range is brought into it; not a number is ignored. */
void orni_set(orni* s, int param, float value);
float orni_get(const orni* s, int param);
/* The wings that are seen: where the fore pair is (0..1 of a beat, 0 half way up and rising) and its beats a second. Called once a frame, the sound's own
 * wings go with them, gently, and flap_rate is not looked at; half a second without a call and they beat by themselves again. */
void orni_sync(orni* s, float phase, float beats_per_second);
/* At once where the parameters say (for a cut). On the audio thread, or before that has started. */
void orni_settle(orni* s);
/* The next `frames` of it. Any number of frames. It comes 3 ms late: the limiter looks that far ahead. */
void orni_process(orni* s, float* out_l, float* out_r, int frames);
/* The same, and its layers beside it: the wings, the machinery, the space (wind and echoes). Any of the first six may be NULL. */
void orni_process_stems(orni* s, float* wings_l, float* wings_r, float* act_l, float* act_r, float* space_l, float* space_r, float* out_l, float* out_r, int frames);
/* What it has allocated, bytes. */
unsigned long orni_memory(const orni* s);

#ifdef __cplusplus
}
#endif
#endif
