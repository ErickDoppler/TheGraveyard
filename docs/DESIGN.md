# The Graveyard, the game

Aeroplanes fight over the coast where the great ships were left. Up to 32 players, everyone against everyone, over a local network or the Internet.
It grew out of the screen saver of the same name, which stays in its own folder and repository.

## Decided (26 December 2026)

| Subject | Decision |
|---|---|
| Players | Up to 32, all against all |
| Guns | Two, 833 rounds a minute each: 28 bullets a second, and each one hurts. One in four is a bright tracer |
| Alone on a server | Free flight, birds to shoot. Computer pilots with F5 and F6 |
| Internet | The host's game asks the router to open the port (UPnP) and closes it afterwards; if that fails it says what to do by hand |
| After a death | No board at once. The first mouse button or Space brings the leaderboard, the next one goes back into the fight. After five seconds without a key the camera goes to another who lives |
| Far land | Desert and mountains made from a seed the server shares. One may fly far, but always starts at the graveyard |
| Who gets the kill | Whoever did the critical damage or caused the fire, however the end comes. Without that, the crashed player loses one kill |
| Toolbox and lost parts | They grow back in their last state before they broke |
| Wingspan | The same for every vehicle, the biplane's 10 m; only the dragonfly has 12 m |
| Menu | Art Deco and dieselpunk with science fiction in it; behind it a military map with the plan of the graveyard |

## Damage: one bullet is one hit

| Part | Hits | What happens on the way |
|---|---|---|
| Wing, each section | 3, then it breaks off with all that hangs on it | the section at the root has a fuel tank: 1 hit white smoke, 2 hits black smoke and fire |
| Tail, each section | 3 | |
| Fuselage | 10, then everything falls off it | 3 white smoke, 5 black smoke, 6 fire and black smoke |
| Engine | 5, then it stops | smokes from the first hit; blue if a blue canister is hit; burns from the 4th |
| Propeller, each blade | 2 | |
| Pilot, upper body | 2, then dead; the aeroplane flies on with nobody at the stick | bleeds from the first hit |
| Pilot, lower body | 3 | each makes the controls stiffer; bleeds from the first hit; a fourth kills |
| The Shoal's two beams, each | 5, then it breaks where it was hit last, with its fin and its half of the tailplane | the other beam and the bowl fly on |
| The dragonfly's tail, each ring | 3, then it and all behind it are gone | counts for the fuselage as well |
| The dragonfly's legs, each | 2 to 3, then it is off | |
| Fish bowl | 4, then it shatters | the fish die as a pilot bleeds to death |

Clocks: a burning fuel tank explodes after 2 minutes. A burning engine stops after 1 minute. The tail breaks off after 3 minutes of a burning fuselage.
A pilot who was hit bleeds to death in 5 minutes.

*Critical* means: something burns, the pilot bleeds, the engine has stopped or a part of a wing or the tail is gone. Whoever did that last has the kill until it is all mended.

## Escape in a match

Arrows go to the nearest thing the way they point, in every menu; in the row of aeroplanes they choose as they go, on the clock up and down turn it, a slider takes left and right. Tab goes through all of them in turn.

The menu stands on the left, its lines one under the other; the leaderboard on the right. The host: Back to The Graveyard, End the game (for everybody), Settings, Exit to Desktop. A client: the same, with Exit the game in the second place. Escape once more goes back. The match goes on meanwhile.

## Finding each other

- Everyone starts at the graveyard, no further than 20 km from the others.
- 10 to 30 km: a small triangle over the enemy. Under 10 km it goes, and only the "turn there" marks at the picture's edge are left (in the headset: round the aiming cross).
- J: the map, with everybody on it at any distance.

## In the air to pick up

Once a minute, half way between two players who are within 5 km of each other, never inside anything. They stay until somebody takes them or the match ends.
Health (20 %) mends the pilot. Toolbox (30 %) takes every damaged part one step back. Shield (50 %) takes half of the hits for 10 seconds.
The server chooses the pair, the kind and the middle; every game moves it to the nearest open air by the same rule, so all have it in the same place. One minute is for the whole match, not for each pair; if no two are near enough when it is due, it comes as soon as two are.

## The flyers

Who shoots one has its flock after them (of the great swarm the 16 nearest). They fly a little faster than an aeroplane at full throttle, turn wide, and give up after 45 to 75 seconds, beyond 2.2 km, or when the pilot is lost; then they go back to their places. One that hits counts as two bullets in the frame, as one in the engine, a blade or the pilot.

In a match the flocks are shared, as flocks and not bird by bird. Every game has the same ones by the same dice and the server's clock, and several great swarms go round, nine
kilometres apart. The server has for each only how many are left and whom they are after. It has only those that somebody has had within two kilometres; one that is after somebody is told
to everybody until it is quiet again or dead. Who shoots one sees that one fall; in the other games any one from the middle of the flock falls. Whoever shot last has them after them. Whether they
have lost somebody, or one of them has run into the aeroplane, that player's own game says. The dead are replaced after a quarter of an hour, where nobody sees it.

## The hour

The server has it, for everybody. It begins at what the flip clock says on START THE GAME, stands for a minute, and goes on by itself, two hours at a time. T puts it an hour on: only for the one who runs the server, and only while nobody else is there.

## The network

- UDP, one port (27960 unless changed). The server is a thread of the host's game; the host's own game joins it like any other.
- The password never travels: the server sends a number, the client answers with a keyed hash (HMAC-SHA-256) of it.
- Every game flies its own aeroplane and keeps its own damage; the shooter's game says what it hit. The server passes hits on after checking them (alive, near enough,
  not more often than the guns can fire), chooses where one starts, and keeps the score. It is fair among friends; it does not stop somebody who rewrites the program.

## Stages

1. Menu, settings, server and client, the biplane against biplanes, damage by hits, leaderboard, marks, map.
2. Things to pick up; birds that take revenge when one of their flock is shot.
3. The other five: the octopus on its saddled flyer with two jets, fish in the bowl, the cloud's triplane, the snake's glider, the dragonfly and its rider.
   Each with its own parts and hitbox, all ten metres across but the dragonfly, which has twelve.
4. Desert and mountains from the seed, 120 km of sight.
5. Computer pilots.

## Colours (32), and choosing the aeroplane

Every aeroplane has vivid parts of its own: exhaust tubes, propeller tips, lights, glass or painted wing ends. One of 32 tones (`src/game/tone.hpp`) colours them, the smoke, the marks, the map and the leaderboard. It is chosen with the slider under the turning aeroplane, and goes through the server, so that everybody sees it.

All have a span of 10 m; the dragonfly 12 m. The octopus rides a giant "bird" with a saddle.

## Where it stands (2026-12-26)

Stage 1 is built: menu, settings, server and client, the biplane, hits, leaderboard, marks, map. Not tried yet: a headset, a real router, two separate computers.
Stage 3 is built (`src/saver/crafts.cpp`): the other five fly, are hit and fall apart. Stages 2 (pickups, angry birds) and 4 (desert and mountains) are built too. Stage 5 (computer pilots) is built.

### The computer's pilots

`src/game/pilot.cpp` is one pilot, `src/game/bots.cpp` all of them: each is a real client of the server on 127.0.0.1, on one thread of their own at 60 a second.
They know the place through `src/saver/air.hpp` and fly by the player's own law (`src/saver/flight.hpp`), so nothing in the aeroplane is better than a player's.
What they see is a memory of how things stood one reaction ago: 0.80 s easy, 0.40 normal, 0.34 hard, 0.28 insane. All else in `Trained` is how well they lead a
target, how steady the hand is, how many G a turn may have (`force`: 3, 4, 6, 10; 0 would be all the aeroplane can, as a player), and whether they hide behind wrecks (insane only).
`flies()` keeps to that limit itself (`weighs()`, level flight is 1 G). Who has one looks further ahead, goes slower among the wrecks, turns round earlier before the world's end, and rolls
the wings until the pull goes straight to where it wants to be. At the very end of the sky and of the coast the air turns everybody, limit or not. How each shoots is drawn by lot: past the aim,
at the middle, wildly, only from near, or first to frighten. They do not shoot at the wild flyers and fly through them unhurt.
`matchtest pilots` flies them against each other without the network, `matchtest bots` over it.

### The far land

- `src/world/farland`: the height and the rock of any place, from the place and a seed only. The host rolls the seed anew for each game and tells it to all who join; `--land N` fixes it for a test.
- Round the graveyard: dunes, star dunes and crescents, mesas, dry channels, a coast with islands and a far shore, and mountains to about 3 km high from 30 km out.
- `src/world/farsheets`: seven sheets round the eye, cells of 8 to 512 m, blended by distance. A height once seen does not change; only new strips are worked out, beside the game.
- Sight ends in haze at 120 km and beyond. Flying into the land is a crash wherever it is. The wide map (J) shows it all.
- `landtest` checks it: the same twice, no step at the graveyard's edge, mountains present, what it costs.

The dragonfly's wings are heard through `ornithopter` ([ORNITHOPTER-README.md](ORNITHOPTER-README.md)), in step with the beat that is seen.

## The five (27 December 2026)

- **Octopus** on a living flyer with two jets. Each jet takes what an engine takes; on one it pulls to the side. Its sound is `biojet` (BIOJET-README.md), and hurt it cries as the birds do.
- **Fish** in a bowl that is full of water to its top: no surface, so nothing in it has to slosh; bubbles rise. Three holes, the fourth bullet shatters it, and they have five minutes.
- **Cloud**: a density marched through in the fragment shader (`cloudAlong`), lit through itself. What is in it (hoops, strap, goggles, arms) shows through as much of it as lies before. From its own seat it is not drawn. Bullets meet a plain ball.
- **Snake** in its glider.
- **Dragonfly**, 12 m: an ornithopter. Fore and hind wings beat against each other, about 28 degrees either way, and twist along their length (`Shape::beat`, `Shape::twist`); bullets meet them where they are. Its rider is a jumping spider: eight or eleven layers of fur, each only its hairs' places.
- All but the octopus's share the sound of the biplane's engine.

## The dead (27 December 2026)

**Living aeroplanes.** The Octopus's bird and the dragonfly do not explode: they burst, blue and green (`Shape::juice`, `World::splatter`). Sheets that tear into nets, drops, strings, mist; what lands stays as a stain. A sound of its own (`Bangs` kind 7).

**Pilots** are dolls when they die (`src/saver/doll.hpp`): joints held together by distances; the skeletons are written where the pilots are made, `Kit::flesh()` binds the skin to them, `GRAVEYARD_DOLL` (kit.hpp) moves it. Each computer works out its own; nothing of it goes through the network.

| Who | What becomes of it |
| --- | --- |
| The Horned One, the Snake | Stay in their straps, head and arms swing with how the aeroplane moves; now and then something still jerks |
| The Octopus | Slips off its bird and falls by itself |
| The Rider | The dragonfly lets go of it; it tumbles away |
| The Shoal | The bowl breaks: splinters, water, and each fish falls for itself, beating its tail. (Four holes break the bowl; the fish live five minutes more in it, as decided, and fall out when they die) |
| The Cloud | Is blown away; its goggles, hoops and steel arms dangle |

**The bird** has a body under its hide (`crafts.cpp`, materials `kMeat`, `kRib`, `kOrgan`, `kFlay`). `World::tears()` turns the hurt cells into at most 32 wounds (`uWound`); `GRAVEYARD_TORN` (kit.hpp) asks how torn a place is, and from that the hide opens in ragged holes, rags of it flutter, red muscle shows, then bones, which break and stand out, then lungs, heart, liver, gut. It bleeds blue, back with the wind, and does not smoke; its jets do. Dead it is a limp body with a skeleton of its own (`Shape::carcass`, `limps()`): wings fold, it twitches, lies on sand or wreck, floats about 14 seconds and sinks.

**The dragonfly** has no bones (`Shape::rings`). Each ring of its tail, its head and each leg is a segment and comes off by itself; lost, it falls apart into them. Holes in its shell show white meat, a little green; no rust, no soot. Its hind legs hold the rider tighter in a manoeuvre, and now and then one lets go to take hold anew (`Grip`); they open when the rider is gone.

**The Shoal's aeroplane** is a bowl and two beams (`Shape::beams`), and falls as those: `scatter()`.

A length of a wing that beats is all flap to the cells; it hangs on the length before it (end of `buildOther`), so what is outside of a break goes with it.

**Watching.** Five seconds dead without a key: a cut to another who lives, whoever is nearest to an opponent, and slowly round that one. The mouse turns the camera, the wheel goes nearer; two seconds later it goes on round. When that one is lost, four seconds with the wreck, then the next. In the headset the camera does not go round by itself. `World::watch()`, `chooses()`, `orbits()`.

## Small things (27 December 2026)

- The loader: the name as in the menu, in gold, and a gold line for how far it is (`loader()` in main.cpp).
- The wheel from the pilot's seat draws the distance nearer, up to ten times (`World::dolly()`, `lens`); mouse, shaking and marks are scaled to it. Leaving the seat ends it. Not in the headset: a narrowed picture there makes one ill.
