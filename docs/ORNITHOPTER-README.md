# ornithopter: the sound of the dragonfly's wings

A real-time synthesizer in C++17 with a plain C interface ([src/dsp/ornithopter.h](../src/dsp/ornithopter.h)). No samples, no files,
nothing beyond the standard library (the live player of the tester uses SDL3, which the game has anyway).

- **OrnithopterWingSynth** (`src/dsp/ornithopter_wing_synth`): four wings, each with its own speed through the beat. The way down
  is a short dry stroke, bright, with little in the middle; the way up is hardly heard. **The wings break each other's sound**: twice
  in every beat a hind wing goes past the fore wing of its side. Each then shuts the other off, the air between them is squeezed out
  in a chop, and before and after that each is heard once more off the other, the nearer the sooner. So a beat is two strokes and a
  pause, at full power too, and never an even hiss. Under it a steady thrum at 47 to 58 Hz, and gears that groan under load.
- **OrnithopterSpaceSynth** (`src/spatial/ornithopter_space_synth`): the slipstream (cut by the wings as well) and the breathy tone of the trailing edges, the
  cushion of air near the ground, and the halls and canyons (`src/spatial/rooms`, shared with the bio-jet).
- `src/dsp/finish.hpp`: the saturation, the comfort stage and the limiter, shared with the bio-jet. `src/cli/orni_main.cpp`: the tester.

## Parameters

Set from any thread, at any time (`orni_set`). Out of range is clamped, not-a-number is ignored.

| Name | Range | What it does |
|---|---|---|
| `flap_rate` | 0..1 | 6 to 18 beats a second. Follows in about a third of a second |
| `collective_pitch` | 0..1 | bite: the weight of the thump, the load on the machinery. Each stroke takes its pitch as it begins; a sudden pull is a bite of air and a groan |
| `throttle` | 0..1 | what the machinery gives |
| `airspeed` | 0..1 | wind, its tilt, the trailing edges |
| `glide_blend` | 0..1 | beating .. wings held still: sails and spars |
| `phase_offset` | 0..1 | how much of a beat the hind pair is behind the fore pair |
| `obstacle_proximity`, `obstacle_clearance` | 0..1 | a surface near, and the room left: duller, narrower, and a swell below 105 Hz |
| `cavity_size`, `reverb_send` | 0..1 | from a hangar to a canyon; how much goes there |
| `distance`, `pan` | 0..1, -1..1 | where the wings are from the listener |
| `wing_gain`, `actuation_gain`, `wind_gain`, `master_gain` | 0..2 | |
| `comfort` | 0..1 | how much of 2.5 to 7 kHz is held back (0.25) |

`orni_sync(s, phase, beats_per_second)`, called once a frame, ties the sound to wings that are seen: 0 is half way up and rising,
0.25 the top, 0.75 the bottom. `flap_rate` is not looked at then. Half a second without a call and the wings beat by themselves again.

### Phase offsets

| `phase_offset` | |
|---|---|
| 0.00 | all four together: one hard stroke to a beat, and nothing for the wings to break |
| 0.25 | a close double stroke |
| 0.35 | two strokes and a pause (0.39 is nearest to the recording it was made after) |
| 0.50 | one pair against the other: strokes evenly apart, the smoothest |
| 0.65 | the game's dragonfly, as it is drawn (its hind pair is 0.35 ahead) |

## Why it does not hurt or buzz

- No resonance sharper than Q 3.4, and that one is air, not a tone. The pumps and gears are raised cosines to a whole power: nothing folds back.
- No two strokes are as strong or quite in time, and the hind pair wanders a little against the fore pair: it does not drone.
- Saturation is `tanh` at twice the rate. Every gain runs in a straight line over 32 frames; the filters are the stable kind that may be swept.
- The limiter looks 3 ms ahead and holds -1 dB. Denormal numbers are switched off while it runs, and the processor's setting is put back.

## Cost

About 1 MB, all of it taken in `orni_create`; `orni_process` never allocates, locks or waits. 2.5 % of one core of the machine it was
made on at 48 kHz (`orni_cli --bench` says what it is on yours). The sound is the same whatever the size of the blocks asked for.

## In a game

```c
orni* s = orni_create(48000.0f, 1);

/* the sound card's thread: */
orni_process(s, left, right, frames);              /* any number of frames */

/* the game's loop, once a frame: */
orni_sync(s, wing_phase, beats_per_second);        /* or orni_set(s, ORNI_FLAP_RATE, ...) */
orni_set(s, ORNI_COLLECTIVE_PITCH, 0.22f + 0.5f * throttle + 0.75f * pull);
orni_set(s, ORNI_THROTTLE, throttle);
orni_set(s, ORNI_AIRSPEED, speed / 120.0f);
orni_set(s, ORNI_GLIDE_BLEND, engine_dead ? 0.8f : 0.0f);
orni_set(s, ORNI_OBSTACLE_PROXIMITY, 1.0f - nearest_wall / 60.0f);
orni_set(s, ORNI_REVERB_SEND, 0.75f * share_of_directions_with_a_wall);

orni_destroy(s);                                   /* after the sound card has stopped */
```

The game does this in `src/saver/main.cpp` (`Sound::hear`).

## The tester

```
cmake --build build --target orni_cli
orni_cli --out folder                  the built-in demonstration: wings.wav, actuation.wav, space.wav, mix.wav
orni_cli --out folder --script my.txt  lines of:  <second> <parameter> <value> [seconds to get there]
orni_cli --check                       throws every number about for a minute: no clicks, nothing over, all of it numbers
orni_cli --bench
orni_cli --live                        plays; type:  collective 0.9 0.2    flap_rate 0.7 2    glide 1 2    quit
```

The demonstration: 0 s hover, 8 s cruise with the pairs further and further apart, 17 s heavy climb, 25 s sprint, 31 s dive with the
wings held still, 37 s the bite back into the air, 42 s skimming the ground, 49 s among great walls, 59 s away.
