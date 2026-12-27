# aerosynth: the biplane's sound

A real-time synthesizer in C++17 with a plain C interface ([src/dsp/aerosynth.h](../src/dsp/aerosynth.h)). Two coupled
layers, no samples, no files, no dependencies beyond the standard library:

- **EngineSynth** (`src/dsp`): nine cylinders fire in turn into a pipe with its own echo; over it induction, propeller chop,
  a hum under the firing and a phase-modulated exciter whine through a comb tuned to the crank.
- **WindAcousticSynth** (`src/spatial`): three bands of noise and five singing struts and wires, a wall's echo and shade,
  and `Rooms`: six first echoes and eight feedback delay lines.

## Parameters

Set from any thread, at any time (`aero_set`). Out of range is clamped, not-a-number is ignored.

| Name | Range | What it does |
|---|---|---|
| `throttle` | 0..1 | firing rate through a flywheel that lags; opens the intake and exhaust filters, adds saturation; the turbine spools up behind it |
| `load` | 0..1 | how hard the propeller pulls: a few revs fewer, more growl and hum |
| `mixture_fault` | 0..1 | uneven firing, wandering revs, now and then a cough of its own |
| `misfire_rate` | 0..1 | the share of firings that fail; each costs revs, and the next one is louder |
| `scifi` | 0..1 | how much of the turbine and the exciter is heard (0.6) |
| `airspeed` | 0..1 | wind: gain, brightness, the pitch of the wires; it surges while speed is gathering |
| `obstacle_proximity` | 0..1 | a wall beside: less hiss, a narrower picture, a comb echo, a duller sound |
| `obstacle_clearance` | 0..1 | how far off that wall is: the delay of its echo, 0.7 to 24 ms |
| `obstacle_side` | -1..1 | on which hand it is |
| `cavity_size` | 0..1 | from a hangar to a canyon: echoes 0.03 to 0.9 s, a tail of 1 to 7 s |
| `reverb_send` | 0..1 | how much goes there. Coughs go further than the steady engine |
| `distance`, `pan` | 0..1, -1..1 | where the engine is from the listener |
| `engine_gain`, `wind_gain`, `master_gain` | 0..2 | |
| `aero_cough(s, strength)` | 0..1 | an event: missed firings, one to four backfires, the revs sag quickly and come back slowly |
| `AERO_RPM`, `AERO_SPOOL` | read only | with `aero_get` |

## Cost

About 1 MB, all of it taken in `aero_create`; `aero_process` never allocates, locks or waits. About 7 % of one core of the
machine it was made on at 48 kHz (`aerosynth_cli --bench` says what it is on yours). Parameters are followed every 32
frames and smoothed. Denormal numbers are switched off while it runs, and the processor's setting is put back.

## In a game

```c
aero_synth* s = aero_create(48000.0f, 1);

/* the sound card's thread: */
aero_process(s, left, right, frames);              /* any number of frames */

/* the game's loop, once a frame: */
aero_set(s, AERO_THROTTLE, plane.throttle);
aero_set(s, AERO_AIRSPEED, speed / 120.0f);
aero_set(s, AERO_OBSTACLE_PROXIMITY, 1.0f - nearestWall / 60.0f);
aero_set(s, AERO_CAVITY_SIZE, meanDistanceRoundAbout / 320.0f);
aero_set(s, AERO_REVERB_SEND, 0.75f * shareOfDirectionsWithAWall);
if (backfired) aero_cough(s, 0.8f);

aero_destroy(s);                                   /* after the sound card has stopped */
```

`src/saver/main.cpp` (class `Sound`) does just this. Stop the sound card before `aero_destroy`. One thread only may call
`aero_process`. After a cut, `aero_settle` jumps to the new values with no run up.

## The tester

```bat
aerosynth_cli --out folder               the built-in demonstration: engine.wav, wind.wav, mix.wav
aerosynth_cli --out folder --script my.txt
aerosynth_cli --bench
aerosynth_cli --live                     plays; type:  throttle 0.9 2    cough 1    airspeed 0.8 3    quit
```

A script has a line for each change: `<second> <parameter> <value> [seconds to get there]`, or `<second> cough <strength>`.
`--script -` reads it from standard input. `engine.wav` and `wind.wav` are the dry layers; `mix.wav` has the wall, the
rooms and the limiter as well.
