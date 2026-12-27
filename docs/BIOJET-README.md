# biojet: the sound of the octopus's living flyer

A real-time synthesizer in C++17 with a plain C interface ([src/dsp/biojet.h](../src/dsp/biojet.h)). No samples, no files,
nothing beyond the standard library (the live player of the tester uses SDL3, which the game has anyway).

- **BioJetSynth** (`src/dsp/biojet_synth`): a diaphragm's thrum (42 to 74 Hz), rounded pulses of pressure through three broad
  hollows of a throat, and velvet air that comes with the pulse.
- **BioSlipstreamSynth** (`src/spatial/bio_slipstream_synth`): pink and brown air along the skin, three slow shallow flutters;
  what a near surface takes away; and the hollow places: four all-pass smears a side, six first echoes, eight modulated feedback lines.
- `src/dsp/biojet.cpp`: the interface, the comfort stage and the limiter. `src/cli/biojet_main.cpp`: the tester.

## Parameters

Set from any thread, at any time (`biojet_set`). Out of range is clamped, not-a-number is ignored.

| Name | Range | What it does |
|---|---|---|
| `thrust` | 0..1 | how hard it blows: the hollows open, the air grows, the pitch glides up |
| `mantle_pressure` | 0..1 | how full it holds itself. Follows slowly: about 0.45 s up, 0.95 s down |
| `exertion` | 0..1 | at ease .. straining: warmer, breathier, a little unsteady |
| `pulse_rate` | 0..1 | 0 is an even stream; above it beats, 1.3 to 4.2 a second |
| `biojet_chuff(s, strength)` | 0..1 | one soft beat: 75 ms in, 420 ms out, all cosines. Four may overlap |
| `airspeed` | 0..1 | wind: gain, tilt, how quick the flutter is |
| `obstacle_proximity`, `obstacle_clearance` | 0..1 | a surface beside, and how much room is left: softer top, narrower picture, damped |
| `cavity_size`, `reverb_send` | 0..1 | from a hollow to a huge shaft; how much goes there |
| `distance`, `pan` | 0..1, -1..1 | where the jets are from the listener |
| `jet_gain`, `wind_gain`, `master_gain` | 0..2 | |
| `comfort` | 0..1 | how much of 2.5 to 7 kHz is held back (0.6) |

## Why it does not hurt

- No resonance sharper than Q 2.2. The pulse is a raised cosine to a whole power: it has 2, 6 or 14 overtones and none above, so nothing folds back.
- The one stage that bends the wave runs at twice the rate, with half-band filters both ways.
- Every gain runs from block to block (32 frames) in a straight line; the filters are the stable kind that may be swept.
- **Tuning the comfort**: `comfort` 0 is raw; 0.6 takes 18 % of the band always, and up to half of it when it stands out; 1 is dull.
  The limiter looks 3 ms ahead, holds -1 dB and lets go in 160 ms (`kMost`, `look_`, `let_` in `biojet.cpp`). All that is heard is 3 ms late.
- Denormal numbers are switched off while it runs, and the processor's setting is put back.

## Cost

About 1 MB, all of it taken in `biojet_create`; `biojet_process` never allocates, locks or waits. 1.6 % of one core of the
machine it was made on at 48 kHz (`biojet_cli --bench` says what it is on yours).

## In a game

```c
biojet* s = biojet_create(48000.0f, 1);

/* the sound card's thread: */
biojet_process(s, left, right, frames);            /* any number of frames */

/* the game's loop, once a frame: */
biojet_set(s, BIOJET_THRUST, throttle);
biojet_set(s, BIOJET_MANTLE_PRESSURE, 0.25f + 0.65f * throttle);
biojet_set(s, BIOJET_EXERTION, wounds);
biojet_set(s, BIOJET_AIRSPEED, speed / 120.0f);
biojet_set(s, BIOJET_OBSTACLE_PROXIMITY, 1.0f - nearestWall / 60.0f);
biojet_set(s, BIOJET_REVERB_SEND, 0.75f * shareOfDirectionsWithAWall);
if (askedForMore) biojet_chuff(s, 0.8f);

biojet_destroy(s);                                 /* after the sound card has stopped */
```

`src/saver/main.cpp` (class `Sound`) does just this, and goes from the engine's sound to this one in half a second when the
aeroplane is changed. Hurt, the flyer cries as the birds do (class `Bangs`, kind 6): when it is hit, at most once in 0.8 s.

## The tester

```bat
biojet_cli --out folder                  the built-in demonstration: biojet.wav, slipstream.wav, mix.wav
biojet_cli --out folder --script my.txt
biojet_cli --check                       throws every number about for a minute: no clicks, nothing over, all of it numbers
biojet_cli --bench
biojet_cli --live                        plays; type:  thrust 0.9 2    chuff 1    airspeed 0.8 3    quit
```

A script has a line for each change: `<second> <parameter> <value> [seconds to get there]`, or `<second> chuff <strength>`.
The demonstration: 0 at rest, 3 a long swell, 11 beats, 17 chuffs, 21 a glide, 27 close by a wall, 33 a huge shaft, 46 straining, 54 going away.
