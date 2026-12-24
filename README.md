<p align="center">
  <img src="docs/icon.png" width="118" height="118" alt="">
</p>

<h1 align="center">Downhill for Windows</h1>

<p align="center">
  <strong>Backcountry snowboarding, now on Windows, with DLSS, Frame Generation and mountains built from real terrain scans.</strong><br>
  <strong>Vibecoded by Claude.</strong><br>
  Pick your line down Halden East Face. Land a trick and watch it back from four angles.
</p>

<p align="center">
  <a href="#play-on-windows">Play</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#replays">Replays</a> ·
  <a href="#ways-to-ride">Modes</a> ·
  <a href="TRACKS.md">Make a track</a> ·
  <a href="ROADMAP.md">Roadmap</a> ·
  <a href="CREDITS.md">Credits</a> ·
  <a href="CONTRIBUTING.md">Contribute</a> ·
  <a href="LICENSE">MIT</a>
</p>

<p align="center">
  <picture>
    <source media="(prefers-reduced-motion: reduce)" srcset="docs/ride.jpg">
    <img src="docs/gameplay.gif" width="800" alt="A rider in orange launches off The Edge, lands a backflip 720 melon and rides out through powder.">
  </picture>
  <br>
  <sub>The Edge · Backflip 720 melon · 26,810 points</sub>
</p>

## Credit where it is due

**Downhill was made by [ethanplusai](https://github.com/ethanplusai). The original game is [ethanplusai/downhill](https://github.com/ethanplusai/downhill), and this is an unofficial fork of it.** The rider, the physics, the snow, the sound, the replays, the look and Halden East Face are all from the original, and so are the Mac instructions further down this page. If you like the game, star the original.

What this fork adds was **vibecoded by Claude** (Anthropic's AI) for [colemanuk82](https://github.com/colemanuk82):

- a Windows version, on Vulkan 1.3
- NVIDIA DLSS and Frame Generation
- more than one mountain, and a [method for building new tracks](TRACKS.md) from real laser scans
- six real Swiss mountains, from an easy forest cruise to an expert face
- rails, grinds with balance, a superpipe and six designed maps
- racing against five rivals, slalom, time trials, practice, freeride and an eight-event tour
- snow that keeps the shape of every turn and landing, and four kinds of it
- named grabs, presses, linked tricks, goals and hidden snowmen on every mountain
- an options menu, photo mode, a choice of light, and music from a folder of your own
- life on the mountain: a chairlift, animals, birds, people, a groomer at dusk
- safety netting, piste markers, national flags and a crowd at the finish

Both the original and the additions are under the [MIT license](LICENSE), copyright ethanplusai and Downhill contributors. Terrain data and third-party parts have [their own terms](CREDITS.md).

| ![The rider sets off from a groomed bench with a snow-covered Swiss range ahead.](docs/bruson-start.jpg) | ![The rider is upside down over a piste cut through snow-laden firs.](docs/bruson-trees.jpg) |
| --- | --- |
| **Bruson.** The mountains ahead are the real ones. | **The trees** mostly stand where the scan found them. Gaps in it are filled to match the forest around. |

## Ways to ride

Everything is open from the start. Nothing has to be unlocked.

| | What it is |
| --- | --- |
| **World Tour** | Eight events on eight maps, in different snow. Points for every place, against the same five rivals |
| **Race** | Six on the line, first down wins. Gates and clean landings give a burst of speed |
| **Time trial** | You, the clock and the ghost of your best run |
| **Slalom** | Down the last stretch of the mountain between pairs of poles. A miss costs three seconds |
| **Score run** | The original: gates, tricks and time, all for points |
| **Practice** | Other riders on the hill and no result. Mark a spot, and go back to it as often as you like |
| **Freeride** | The mountain to yourself, on or off the piste |

| ![Six riders in different colours on the start line under national flags.](docs/race-start.jpg) | ![A rider following a rival's track through deep powder, past orange netting.](docs/race-powder.jpg) |
| --- | --- |
| ![Riding between slalom panels in golden light.](docs/slalom.jpg) | ![The run in to the finish, with flags, banners and a crowd.](docs/finish.jpg) |

**The rivals** are Mika, Yuna, Bastien, Dax and Ingrid. Each has their own colours and their own strengths, and they carve, jump and leave tracks in the same snow as you. They come in three strengths: cruising, quick and fierce.

**The snow** can be natural, fresh powder, icy hardpack or spring slush. Each rides, looks and marks differently. Turns cut a furrow, braking ploughs one, and a landing leaves a crater.

**The light** can be the mountain's own, daylight, golden hour, dusk or moonlight. Press **B** on the title screen.

**Goals.** Every mountain has five things to do on a score run, in practice or freeride: a speed, a jump, a trick, a long grind, a run without a fall. The pause screen lists them. On most, one of the five is to find five snowmen hidden beside the run. The numbers are measured for each mountain, like the medals.

**Medals** are measured, not typed in: the game rides each run itself, in the snow you picked, and sets gold, silver and bronze from that. So a track you add gets fair ones too.

## The mountains

| | Level | Length | Drop | What it is |
| --- | --- | --- | --- | --- |
| **Halden East Face** | Medium | 1.42 km | 586 m | The original. Invented by ethanplusai |
| **Grindelwald** | Easy | 2.80 km | 676 m | Forest and meadow, with the big Oberland faces above |
| **La Dôle** | Easy | 2.80 km | 788 m | Rounded Jura forest, looking out over the lake basin |
| **Bruson** | Medium | 1.45 km | 584 m | Open alp into larch and fir |
| **Saas Glacier** | Medium | 2.80 km | 806 m | A long run down open, high ground. No trees |
| **Saas Black** | Hard | 2.60 km | 1,124 m | Steep, high and fast |
| **Zermatt** | Expert | 1.70 km | 818 m | The slopes under the Matterhorn, up to 82% steep |

| ![Riding through forest under a tall dark peak.](docs/grindelwald.jpg) | ![A gate above a sea of cloud.](docs/ladole.jpg) |
| --- | --- |
| ![Landing on an open glacier slope.](docs/saasblue.jpg) | ![High in the air over a steep white face.](docs/saasblack.jpg) |

All but Halden are real places, built from laser scans. The runs on them are not real pistes.

## The parks

Six designed maps, set in the same scanned mountains, with rails, boxes, logs, big pipes, rooftops and a superpipe. They are a tribute to the snowboarding games of the late 1990s. The layouts and names are new. No map, art or code comes from any of those games.

| | Type | Level | What it is |
| --- | --- | --- | --- |
| **Lantern Village** | Downhill | Medium | Through a village at dusk. Fences, walls and roofs to grind |
| **Amber Wood** | Downhill | Hard | Banked bends in snow trenches at golden hour, with fallen logs |
| **Pipeworks Gulch** | Downhill | Expert | A canyon with big bendy pipes to ride |
| **Scrapyard Park** | Slopestyle | Easy | Three lines of rails, boxes and kickers |
| **Moon Pipe** | Superpipe | Medium | 560 m of halfpipe by moonlight |
| **Skyhook** | Big air | Hard | One jump |

| ![A box slide past chalets with lit windows.](docs/lantern.jpg) | ![Riding a long green pipe that bends down a canyon.](docs/gulch.jpg) |
| --- | --- |
| ![A log ride in low golden sun.](docs/amberwood.jpg) | ![A striped box in a park among the trees.](docs/scrapyard.jpg) |

## Life on the mountain

A chairlift runs beside most of the runs. Hares, foxes, chamois and ibex graze off the piste and bolt if you come close. Choughs and an eagle circle, people watch from behind the nets, and there are other skiers, a photographer at the biggest jump, a groomer at work, snow guns, paragliders, a balloon and a rescue helicopter. Trees let go of their snow as you pass.

| ![A chairlift with riders, over snowy firs.](docs/lift.jpg) | ![Chamois grazing at the edge of the forest.](docs/chamois.jpg) |
| --- | --- |
| ![A snowman in a blue hat and a scarf.](docs/snowman.jpg) | ![The sound page of the options.](docs/options.jpg) |

### Grinding

Jump on to anything long and narrow, or ride straight on where it starts low. Then **balance with left and right**: the marker drifts, faster the longer you stay on, and you fall if it reaches either end. Land with the board turned sideways, or with brake held, to slide instead of grind. That is harder and pays more. Hold jump and let go to hop off. Longer grinds pay more, and in the parks each clean trick raises the multiplier. A repeat is worth less.

### Grabs, presses and linked tricks

Hold jump again in the air to grab. **The direction held as the grab starts picks which one**, and holding on bones it out for more points.

| Held | Grab |
| --- | --- |
| Nothing | Melon |
| Left or right | Indy |
| Tuck | Nose grab |
| Brake | Tail grab |
| Tuck and brake | Method |
| Brake and a side | Stalefish |
| Tuck and a side | Mute |

On the snow, hold **tuck and brake together** to press on the tail, and steer to butter it round. Do not hold it too long. A press also keeps a chain going: land clean, press, hop into the next trick, and every link is worth more.

### In the pipe

Steer up a wall and the lip throws you up and back on to the same wall. Spin, flip and grab in the air, then steer for the other side.

## Play on Windows

You need Windows 10 (version 2004) or 11 and a graphics card with Vulkan 1.3. See [windows/README.md](windows/README.md) for building, controls, settings and the NVIDIA files that switch on DLSS. On the title screen, **up and down** change the mode and **left and right** the mountain. **C** changes the snow and **V** the rivals.

## Options

Press **O** on the title or pause screen, or **View** on a controller. Five pages: display, sound, ride, controls and accessibility. Every key can be changed. There are separate volumes for effects, crowd and music, help with landings and rails for anyone who wants it, camera distance and shake, HUD size, high-contrast gates and fewer flashes.

## Music

Put MP3, OGG, WAV or FLAC files in a folder called `music` beside `Downhill.exe`. Files in `music\menu` play on the title screen. **N** skips a song. The music thins out in big air and comes back as you land. Saved replays have no music in them.

No songs are in this repository, because Pixabay's license lets anyone use its music in a game but not pass the files on by themselves. The game was put together with these, all free from [Pixabay](https://pixabay.com/music/): [the list](windows/MUSIC.md).

## Photo mode

Press **F** while riding or paused. Fly the camera, zoom and tilt it, then **Return** saves a PNG without letters in `Pictures\Downhill`.

## Build and play on a Mac

These are the original's instructions. The files in `src` are shared with the Windows version and have been changed for it. The Mac build of this fork **has not been tested**, so for a Mac use [the original](https://github.com/ethanplusai/downhill).

You need an **Apple silicon Mac running macOS 14 or later** and Xcode or the Command Line Tools. If you need the tools, run `xcode-select --install` first.

```sh
git clone https://github.com/ethanplusai/downhill.git
cd downhill
./scripts/build.sh
open build/Downhill.app
```

Press **Return** on the keyboard, **A** on Xbox or **Cross** on PlayStation to drop in.

<details>
<summary>Rebuilding, graphics settings and local saves</summary>

The build script uses ad hoc signing for your Mac. It includes the [MIT license](LICENSE) at `Downhill.app/Contents/Resources/LICENSE.txt`. It leaves an existing build untouched. To build another copy, run `./scripts/build.sh build/second-run` and open `build/second-run/Downhill.app`.

Downhill starts in **Maximum Detail** and targets 60 fps. Press **Command + I** to see the display rate and internal resolution. **Command + 1** selects Adaptive HD and **Command + 2** restores Maximum Detail. **Command + J** hides the riding HUD. If the frame rate drops, check for other apps using the GPU.

The game runs offline. Your best score, time and preferences stay on your Mac. Your current highlight stays in memory until you restart or quit. Save it first if you want to keep it.

</details>

## Ride Halden East Face

The course drops **586 metres over 1.42 km**. A clean run through all 21 gates takes a little over a minute. At **gate 8**, go left through gold for the bigger jump or right through blue for speed. Both routes count. Splitting the two pairs of flags breaks your streak.

| ![The rider digs an edge into powder between the trees.](docs/carve.jpg) | ![The rider is upside down over Windlip with the valley below.](docs/flip.jpg) |
| --- | --- |
| **Hold an edge.** Turn early on blue ice. In powder, flatten the board to carry speed or lean in to throw snow. | **Try Windlip.** Approach straight, pop off the lip and tap **Z** as the board leaves the snow. If you add a spin, release it early to land square. |

Every two consecutive gates add 0.5× to your multiplier, up to **5×**. It applies to tricks too. Beat 92 seconds for a time bonus. Finish without a fall or recovery for another 2,000 points.

## Controls

| Move | Keyboard | Xbox | PlayStation |
| --- | --- | --- | --- |
| Carve or spin | A / D or ← / → | Left stick | Left stick |
| Tuck for speed | W or ↑ | RT | R2 |
| Brake | S or ↓ | LT | L2 |
| Crouch, then release to jump | Space | A | Cross |
| Hold again in the air to grab | Space | A | Cross |
| Backflip / frontflip | Z / X | LB / RB | L1 / R1 |
| Pause or resume | Esc | Menu | Options |
| Ride again from results | Return | A | Cross |
| Mark a spot, in practice and freeride | Q | B | Circle |
| Back to the mark | T | Y | Triangle |
| Press on the snow | Tuck and brake | RT + LT | R2 + L2 |
| Photo mode | F | From the pause menu | From the pause menu |
| Options, from title or pause | O | View | Create |
| Skip a song | N | | |
| Main menu, from pause or results | Home | B, from results | Circle, from results |

Tap a flip button for one rotation. Hold it on a big drop to go around again. **R** restarts the run, **M** toggles sound and **Control + Command + F** toggles full screen.

<details>
<summary>Connecting a controller</summary>

Pair in **System Settings > Bluetooth** or connect by USB if your controller supports it. Downhill recognizes Xbox, DualShock 4, DualSense and other extended gamepads supported by macOS. Prompts follow the device you use. Disconnecting the active controller pauses the ride.

The D-pad can steer, tuck or brake. In the pause menu, move up or down and press **A** or **Cross** to select an item. Press **B** or **Circle** to resume. Toggle landing and collision feedback under **Downhill > Controller Vibration**.

</details>

## Replays

![The replay camera leads the rider into a landing as snow fans out behind the board.](docs/replay.jpg)

Cross the finish and the camera cuts to your best clean landing. The jump in the GIF lasts 2.87 seconds. In the replay, the camera tracks the board through the air, slows down at touchdown and pulls back as you ride away. Stay on the ground and a clean carve can make the cut.

| Action | Keyboard | Xbox | PlayStation |
| --- | --- | --- | --- |
| Watch the current highlight | V | X | Square |
| Skip playback | Esc | B | Circle |
| Save widescreen · 16:9 | E | Y | Triangle |
| Save vertical · 9:16 | P | LB + Y | L1 + Triangle |

Watch mid-run to pause at your current position. Give a landing 1.8 seconds of clean riding to qualify. Turn automatic playback on or off under **Replay > Play Highlight After Finish**.

**Save from pause or results.** Each MP4 renders again at 1080p and 30 fps with stereo sound, no HUD and framing for the chosen orientation. Press **Esc**, **B** or **Circle** to cancel. Find your clips in **Downloads / Downhill Replays** or use **Replay > Show Saved Replays**.

## Under the hood

Downhill runs natively in Objective-C++ and Metal. The [board simulation](src/Sim.h) runs at 120 Hz. It reads the same [snow surface](src/Shared.metal) as the renderer, so the blue patch you see changes how far the board slides. [Audio](src/SnowAudio.h) responds to edge pressure, speed and impact.

The [replay director](src/Replay.h) keeps the last 12 seconds of rider poses, board tracks and spray, plus the best clip. That's how a run you rode from behind can play back from the side.

The full project, including the code, tools, docs and screenshots, is available under the [MIT License](LICENSE).

[Contribute](CONTRIBUTING.md) · [Run the tests](CONTRIBUTING.md#test-your-change) · Built by [Ethan](https://x.com/ethanplusai)
