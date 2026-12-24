# Roadmap: from a downhill run to a full snowboarding game

What is in already: seven surveyed mountains and six parks, rails with balance, a superpipe, race, time trial, slalom, score run, practice, freeride, an eight-event tour against five named rivals, four kinds of snow, tracks and craters in it, nets, flags, crowds, replays.

What is still missing next to the games people remember, in the order it pays off. Sizes: S a contained change, M a new system or screen, L several systems or a lot of content.

## 1. Deeper tricks

| Feature | What the player gets | Looks to | Size | Needs |
|---|---|---|---|---|
| Named grabs and tweaks | A direction with the grab picks indy, melon, method, stalefish, nose, tail; holding on bones it out | SSX Tricky | M | six rider poses, trick names |
| Presses and butters | Nose and tail presses on snow, boxes and rails, spun out of | SSX 3, Amped 2 | M | the balance meter, off rails |
| Combo chain | Presses and grinds hold a chain open from jump to jump; variety pays, repeats do not | SSX 3 | S | presses |
| Switch riding | Landing backwards counts, and riding away switch is worth more | 1080, Amped | S | rider pose |
| Handplants | A hand on the lip of the pipe, held for points | SSX 3 | M | pipe lip, balance |
| Trick meter | Clean tricks fill it; spend it on speed, or on one big signature move | SSX Tricky | M | grabs, chain |

## 2. A reason to come back

| Feature | What the player gets | Looks to | Size | Needs |
|---|---|---|---|---|
| Riders and boards | Pick a rider and one of six boards: speed, edge, float, pop | Cool Boarders, 1080 | M | sim factors, the suit colours that are there |
| Lessons | Ten short ones, from first carve to a held grind, on Halden | Shredders (wished for more) | S | practice mode |
| Hill goals | Five to a mountain: clear this gap, grind that log, pass three riders | SSX 3, Amped | M | markers |
| Snowmen and gaps | Hidden things to find and named gaps to clear | Amped 2 | S | goals list |
| Photographer | A cameraman stands by a jump and calls for a trick | Amped 2, Stoked | M | trick names, a crowd figure |
| Photo mode | Stop the replay, move the lens, save a PNG | Riders Republic | S | replay camera |

## 3. A living mountain

| Feature | What the player gets | Looks to | Size | Needs |
|---|---|---|---|---|
| Models and textures loader | Real props in place of generated ones: see below | | M | glTF reader, texture compression, levels of detail |
| Weather | Snow, cloud and wind that come in during a run and change the snow under you | Stoked | M | snow conditions, fog |
| Grudges | A rival you knock down comes looking for you | SSX Tricky | M | rivals |
| Lift and groomer | A chairlift running overhead, a groomer working at dusk | 1080 | M | loader, or built in code |
| Choose your drop | A map of the mountain; pick where the helicopter leaves you | Steep, Stoked | M | freeride |
| Music and a radio host | Your own music folder first; a host who calls the event later | SSX 3 | S, then M | audio decoder |

## 4. Big pieces

| Feature | What the player gets | Looks to | Size | Needs |
|---|---|---|---|---|
| Split screen | Two riders, one PC | Cool Boarders 2 | M | a second camera, a frame budget |
| Avalanche | A slope that breaks behind you: outrun it | SSX, Grand Mountain Adventure | L | snow volume, sound |
| One connected resort | Ride from the top of one run to the top of another by lift, with no loading | SSX 3 | L | streaming, a large survey |
| Online | Ghosts of friends first, then races | Steep | L | a server |

## Poly Haven

Everything there is [CC0](https://polyhaven.com/license): free to use and to ship, no credit needed (we will give it anyway). Files are downloaded once and shipped at 1K or 2K; the game never calls the site.

| Where | What to use |
|---|---|
| Beside the piste | rock_07, rock_09, rock_face_01, rock_face_02 (20,000 to 30,000 triangles each, cut down further for distance) |
| Glades | [tree_stump_01](https://polyhaven.com/a/tree_stump_01), [tree_stump_02](https://polyhaven.com/a/tree_stump_02), [dead_tree_trunk](https://polyhaven.com/a/dead_tree_trunk), [dead_tree_trunk_02](https://polyhaven.com/a/dead_tree_trunk_02), which can be ground as logs |
| Start hut, finish and villages | [painted_wooden_bench](https://polyhaven.com/a/painted_wooden_bench), [wooden_crate_02](https://polyhaven.com/a/wooden_crate_02), [wooden_barrels_01](https://polyhaven.com/a/wooden_barrels_01), [wooden_lantern_01](https://polyhaven.com/a/wooden_lantern_01), WoodenTable_01 |
| Scrapyard and rooftops | [concrete_road_barrier](https://polyhaven.com/a/concrete_road_barrier), Barrel_01, Barrel_02 |
| Snow | [snow_02](https://polyhaven.com/a/snow_02) powder, [snow_01](https://polyhaven.com/a/snow_01) tracked out, [snow_03](https://polyhaven.com/a/snow_03) slush |
| Cliffs | rock_face, rock_face_03, cliff_side |
| Light in the sky | [snowy_field](https://polyhaven.com/a/snowy_field) day, [snowy_hillside](https://polyhaven.com/a/snowy_hillside) golden |

The firs and pines there run from 400,000 to 17 million triangles, so they are only good for baking distant trees. No chairlift, snow gun, groomer, ski fence or gate turned up; those stay built in code, as the nets and flags are.

First step of the loader: snow_02, two rocks, a stump, a log and a crate, to see what they cost in frame time and download before adding more.

## Suggested order

1. Named grabs, presses, combo chain and switch. The biggest change to how the game feels, and no new assets.
2. The model loader with the first six Poly Haven assets.
3. Riders and boards, lessons, photo mode.
4. Hill goals, snowmen, photographer, weather.
5. Lift and groomer, choose your drop, music folder, grudges.
6. Split screen, then avalanche.
