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
- **LOBBY FIRST** goes to a room where one can talk, see who is there and choose an aeroplane before flying. The pause menu leads back to it.
- **Over the Internet** the host's game asks the router to open the port (UPnP) and closes it afterwards. If the router does not do that, it says what
  to do by hand. Windows may ask whether the program may use the network: allow it.

- Everybody needs the same version of the game as the server; another one is not let in, and is told why.

**Talk.** F4 opens the chat, in the air as well: the aeroplane then levels out and flies by itself, round what is in its way, until the line is sent. What is said
stands at the top of the picture, beside the leaderboard, and in the lobby.

**Your own server.** F2 lists everybody who is there: mute, kick, ban. A ban goes by address, by ID or by name, for a minute, an hour, a day or for good.
Ten kicks are a ban. SETTINGS, SERVER has the rest: name, greeting, how many people, computer pilots from the start, the longest delay.

**The dedicated server**, `GraveyardServer.exe`, runs without the game and without a graphics card, in a small window: players, bans, chat and log, and all settings.
`--start` starts it at once, `--settings file` lets several run on one computer. It takes some 300 MB of memory (for a moment 1 GB while it starts).

**The ID** tells the server's owner one computer from another. It is a signature key made out of the number that Windows gave itself when it was installed: new memory, graphics card
or processor do not change it, a new Windows does. The number itself never leaves the computer, and other players do not see the ID. Two honest limits: the
program is open source, so somebody able to rewrite it can also make up an ID (there are bans by address and by name, and a password), and computers whose
Windows was copied from one image can have the same one.

The server checks what it is told, power-ups included: nobody has one that the server has not given. Somebody who rewrites the program can still aim better than a person.

**With and without a headset.** The two play apart, for with a mouse one turns and aims much quicker. Start a game with the headset on, and only players with headsets
can join it; start it without, and only players without. A dedicated server has a tick for it, "VR players only", which counts from its next start. In a game for headsets
the aeroplanes turn as real ones do: 69 degrees a second round, 46 nose up, 20 to the side, and no more than 6 G. Whoever takes the headset off there is flown by
the aeroplane itself for half a minute, and is then in the lobby; the match goes on. Joystick, throttle and pad work in both.

**Computer pilots.** On your own server F5 brings one, F6 sends one away. They come in any aeroplane and any colour, and look like everybody else, on the
leaderboard too. SETTINGS, GAME says how good they are: EASY, NORMAL, HARD or INSANE. They fly the same aeroplanes by the same rules, are hurt the same, and
see an enemy only as late as a person would (0.8, 0.4, 0.34 and 0.28 seconds). EASY turns with 3 G at most, NORMAL with 4, HARD with 6, INSANE with 10; in a game for headsets it is 2, 3, 4 and 5 G, and they turn no quicker than you. If the server is full and a person wants in, one of them leaves.
They also talk: they mock whom they shoot down, rage when they are shot down, and curse the weather when they fly into a wreck. Each of the six has a manner of its own, and
235 lines. It stands at the top of the picture, not in the chat; SETTINGS, GAME turns it off.

## The fight

- The pale blue mark is where the mouse points, the amber ring where the nose and the guns do. Their colours and size are under SETTINGS, ACCESSIBILITY.
- Two guns, 833 rounds a minute each, and every bullet hurts. One in four is a bright tracer.
- A wing section holds 3 hits, the hull 10, the engine 5, a propeller blade 2, a pilot 2 in the body.
- Fuel tanks in the wing roots burn, and explode after two minutes. A burning engine stops after one. A burning hull loses its tail after three.
- The Octopus's flyer and the dragonfly are alive: they do not burn, they bleed.
- Shoot one of a flock and all of it comes for you. Everybody sees the same flocks, how many are left of each and whom they are after.
- A pilot who is hit bleeds to death in five minutes. The Shoal's bowl shatters at the fourth hole.
- The kill goes to whoever did the critical damage, however the end comes. Who crashes unhelped loses one.
- Every half a minute something appears between two players who are near each other, at least 30 m to the side of the line from one to the other. By turns it is one of **health**, a **toolbox** (every damage one step back) or a **shield** (half of all hits, ten seconds), and a glowing **?**.
- What is in a **?** nobody tells you: find out. Another one takes the place of the last. If you are lost while it works, it flies up from there, as good as new, for whoever comes first.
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
| F4 | write to the others |
| F2 | your own server: who is there, mute, kick, ban |
| T | an hour on (your own server, nobody else there yet) |
| V, R | headset on and off; sit straight ahead again |
| N | sound on and off |
| F12, Print Screen | save the picture |
| F1 | all keys; again: game pad, flight stick, headset |
| Esc | the menu |

## Build

Double-click `build.cmd`. It uses `g++`, CMake and Ninja from your `PATH`; whatever is missing is downloaded to `%TEMP%\TheGraveyard-tools`
(SHA-256 checked, nothing is installed). CMake fetches the SDL3 source. The result is `build\TheGraveyard.exe` and `build\GraveyardServer.exe`.

`build\matchtest.exe` tries the server, the network and the rules without a window, `build\landtest.exe` the land.

| Folder | |
|---|---|
| `src/game` | menu, settings, the match, its rules and its server |
| `src/server` | the dedicated server's window |
| `src/game/voices` | what the computer pilots say: plain text, one file for each of the six |
| `src/net` | the network, the ID, and asking the router |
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
