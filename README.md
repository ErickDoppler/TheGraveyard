# The Graveyard

![The menu](docs/pictures/menu.jpg)

A dogfight for up to 32 players, over a local network or the Internet: everyone against everyone, over a coast where the
great ships were left to die. Six pilots, none of them human, each in a flying thing of its own that breaks, burns or
bleeds in its own way. Everything you see and hear is made by the program itself: one file, no downloaded models,
textures or recordings.

![The Octopus](docs/pictures/octopus.jpg)

## Get it

Download the zip from [the latest release](https://github.com/ErickDoppler/TheGraveyard/releases/latest), unzip it and start
`TheGraveyard.exe`. It builds its world first, for about ten seconds. The program is not code-signed, so Windows may warn
before the first start.

Needs 64-bit Windows and a graphics card with OpenGL 3.3. A VR headset with an OpenXR runtime is optional.

## The pilots

| | |
|---|---|
| ![The Horned One](docs/pictures/horned-one.jpg) **The Horned One**, steel biplane | ![The Octopus](docs/pictures/octopus-wounded.jpg) **The Octopus**, on a living flyer with two jets |
| ![The Shoal](docs/pictures/shoal.jpg) **The Shoal**, fish in a bowl with a ducted fan | ![The Cloud](docs/pictures/cloud.jpg) **The Cloud**, triplane |
| ![The Snake](docs/pictures/snake.jpg) **The Snake**, glass-winged glider | ![The Rider](docs/pictures/rider.jpg) **The Rider**, carried by a dragonfly |

They differ in looks and in where they can be hit. Speed, guns and agility are the same.

## Play together

![Choosing an aeroplane](docs/pictures/choose.jpg)

- **START THE GAME** runs a server inside your game and takes you into it. Port (UDP 27960 unless you change it), password and
  the number of kills that wins are under **SETTINGS**.
- **JOIN THE GAME** asks for the address of whoever started it: `192.168.x.x` on the same network, the public address over the Internet.
- **Over the Internet** the host's game asks the router to open the port (UPnP) and closes it afterwards. If the router does not do that, it says what
  to do by hand. Windows may ask whether the program may use the network: allow it.

It is made for friends: the server checks what it is told, but does not stop somebody who rewrites the program.

**Computer pilots.** On your own server F5 brings one, F6 sends one away. They come in any aeroplane and any colour, and look like everybody else, on the
leaderboard too. SETTINGS, GAME says how good they are: EASY, NORMAL, HARD or INSANE. They fly the same aeroplanes by the same rules, are hurt the same, and
see an enemy only as late as a person would (0.8, 0.4, 0.34 and 0.28 seconds). EASY turns with 3 G at most, NORMAL with 4, HARD with 6, INSANE with 10. If the server is full and a person wants in, one of them leaves.

## The fight

- The pale blue mark is where the mouse points, the amber ring where the nose and the guns do. Their colours and size are under SETTINGS, ACCESSIBILITY.
- Two guns, 833 rounds a minute each, and every bullet hurts. One in four is a bright tracer.
- A wing section holds 3 hits, the hull 10, the engine 5, a propeller blade 2, a pilot 2 in the body.
- Fuel tanks in the wing roots burn, and explode after two minutes. A burning engine stops after one. A burning hull loses its tail after three.
- The Octopus's flyer and the dragonfly are alive: they do not burn, they bleed.
- Shoot one of a flock and all of it comes for you. Everybody sees the same flocks, how many are left of each and whom they are after.
- A pilot who is hit bleeds to death in five minutes. The Shoal's bowl shatters at the fourth hole.
- The kill goes to whoever did the critical damage, however the end comes. Who crashes unhelped loses one.
- Between two players who are near each other something appears once a minute: **health**, a **toolbox** (every damage one step back) or a **shield** (half of all hits, ten seconds).
- From 10 to 30 km a small triangle marks an enemy; nearer, only arrows at the edge say where to turn. **J** shows everybody on the map.

| | |
|---|---|
| ![Burst](docs/pictures/burst.jpg) The end of a dragonfly | ![The map](docs/pictures/map.jpg) The map |
| ![By night](docs/pictures/night.jpg) By night | ![The desert](docs/pictures/desert.jpg) The desert round the graveyard |

## Keys

**M** goes from one way of flying to the other:

| Key | Keyboard flies | Mouse flies |
|---|---|---|
| W / S | nose down / up | engine power up / down |
| A / D | roll | tail |
| Q / E | engine power up / down | roll |
| Z / X | tail | tail |
| Mouse | look round | where to |

And in both:

| Key | |
|---|---|
| Space, left button | shoot |
| C, right button | decoy flares |
| Ctrl, middle button | smoke in your colour |
| Shift | faster |
| 1 | from outside, or from the pilot's seat |
| Wheel | outside: how near the camera is; in the seat: zoom |
| J, Tab | the map, the leaderboard |
| T | an hour on (your own server, nobody else there yet) |
| V, R | headset on and off; sit straight ahead again |
| N | sound on and off |
| F12, Print Screen | save the picture |
| F1 | all keys; again: game pad, flight stick, headset |
| Esc | the menu |

## Build

Double-click `build.cmd`. It uses `g++`, CMake and Ninja from your `PATH`; whatever is missing is downloaded to `%TEMP%\TheGraveyard-tools`
(SHA-256 checked, nothing is installed). CMake fetches the SDL3 source. The result is `build\TheGraveyard.exe`.

`build\matchtest.exe` tries the server, the network and the rules without a window, `build\landtest.exe` the land.

| Folder | |
|---|---|
| `src/game` | menu, settings, the match, its rules and its server |
| `src/net` | the network, and asking the router |
| `src/saver` | the program (`main.cpp`), the world and its flight (`world.cpp`), the other players (`rivals.inc`), the aeroplanes and their pilots (`biplane.cpp`, `crafts.cpp`), damage, dolls |
| `src/world` | the wrecks, the coast, the desert and the mountains |
| `src/dsp`, `src/spatial`, `src/cli` | the sound: [biplane](docs/SOUND-README.md), [living flyer](docs/BIOJET-README.md), [dragonfly](docs/ORNITHOPTER-README.md) |
| `src/vr` | the headset (OpenXR): [docs/VR-NOTES.md](docs/VR-NOTES.md) |

How it is meant to be, and why: [docs/DESIGN.md](docs/DESIGN.md).

It grew out of [the screensaver of the same name](https://github.com/ErickDoppler/Screensaver-TheGraveyard).

## Taking part

Everybody may download it, fork it and send pull requests. Only the owner approves them and changes `main`.

## License

[MIT](LICENSE). Third-party code keeps its own licences: see [THIRD-PARTY.md](THIRD-PARTY.md).
