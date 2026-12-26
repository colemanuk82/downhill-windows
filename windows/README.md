# Downhill for Windows

This is the Windows version of [Downhill](https://github.com/ethanplusai/downhill), the backcountry snowboarding game by [ethanplusai](https://github.com/ethanplusai). The port was vibecoded by Claude. The ride, the course, the rider, the replays and the sound come from the Mac game's files in `../src`. This folder holds the Windows side. For the game itself, see the [main README](../README.md).

## What you need

- Windows 10 (version 2004) or Windows 11.
- A graphics card and driver with **Vulkan 1.3**. If the game says it needs Vulkan 1.3, update the driver.
- **DLSS** needs a GeForce RTX card.
- **Frame Generation** needs a GeForce RTX 40 series card or later, with hardware GPU scheduling switched on, and the NVIDIA files below.

DLSS and Frame Generation go through NVIDIA Streamline 2.10. Its DLLs are NVIDIA's, not this repository's. Put these beside `Downhill.exe`:

- sl.interposer.dll
- sl.common.dll
- sl.dlss.dll
- sl.dlss_g.dll
- sl.reflex.dll
- sl.pcl.dll
- nvngx_dlss.dll
- nvngx_dlssg.dll
- NvLowLatencyVk.dll

The game runs without them, just without DLSS. Streamline loads only when its DLLs sit beside the game and carry NVIDIA's signature.

## Controls

These keys are specific to Windows. The rest of the controls are in the [main README](../README.md#controls).

| Action | Key |
| --- | --- |
| Change mode, on the Ride page | Up and down arrows |
| Change mountain | Left and right arrows |
| Change the snow | C, or Y / Triangle |
| Change how strong the rivals are | V, or X / Square |
| Change the light | B, or LB / L1 |
| Options | O, or View / Create |
| Photo mode | F |
| Skip a song | N |
| Change the weather | G, or RT / R2 |
| Records | Tab, or RB / R1 |
| Change jacket | The third row of Rider and board |
| Rider and board | R, or LT / L2 |
| Stats, on the rider and board screen | S, or Y / Triangle |
| Hand all stat points back, on the stats page | Delete, or X / Square |
| Career | K, or right stick pressed in |
| Boost | Shift, or B / Circle |
| Swap stance | C, or X / Square |
| Shove left, shove right (on the snow) | Z, X, or LB, RB / L1, R1 |
| Back on the line, or to your mark | T, or View / Share |
| Mark a spot, in practice and freeride | Q, or Y / Triangle |
| Main menu, from pause or results | Home |
| Balance on a rail | Left and right arrows |
| Slide a rail instead of grinding it | Hold the down arrow as you land on it |
| Full screen | F11 or Alt+Enter |
| Cycle DLSS mode | F2 |
| Frame Generation on or off | F3 |
| Adaptive detail, without DLSS | Ctrl+1 |
| Maximum detail, without DLSS | Ctrl+2 |
| Head torch on or off, while riding | L, or D-pad right |
| Next song | N, or D-pad left while riding, paused or on the results. In menus, press the left stick in |
| Show frame rate | Ctrl+I |
| Hide the riding HUD | Ctrl+J |
| Quit | Alt+F4 |

On a controller, D-pad right is the head torch while you ride and left is the next song, so the D-pad no longer steers: use the left stick. D-pad up still tucks and down brakes. A torch turned on or off this way stays so until you go back to the menu or change the option.

Mountains are prizes: five are open at the start and the rest are won, or all opened from Options (`src/Unlock.h`). Before a ride from the Ride page or an open mountain, a Conditions page asks for time, weather and snow. Songs play in one running order that carries on between launches, from `music.dat` beside the game and then the `music` folder ([MUSIC.md](MUSIC.md)).

Everything else is in the options.

## Where things are kept

- Settings: `%APPDATA%\Downhill\settings.ini`
- Ghosts of your best runs: `%APPDATA%\Downhill`, one file for each mountain, mode and snow
- Music: the `music` folder beside the game, see [MUSIC.md](MUSIC.md)
- Photos: `Pictures\Downhill`
- Replays: `Downloads\Downhill Replays`

## Building

Build with MinGW-w64 on Linux, in WSL or in MSYS2. Nothing has to be installed on the PC that runs the game.

```sh
VULKAN_HEADERS=/path/to/folder/that/holds/vulkan windows/build.sh
```

`VULKAN_HEADERS` is the folder that contains `vulkan/vulkan.h`. The script writes `build/windows/Downhill.exe` with `LICENSE.txt` and `FONTS.txt` beside it. Pass another folder as the first argument to change the output. `CXX`, `WINDRES` and `CXXFLAGS` override the compiler settings.

The shaders are already translated and committed in `Shaders.inc`, so an ordinary build needs no shader compiler. Run the shader tool only after a change to the `.metal` files:

```sh
python3 windows/tools/shaders.py --slangc path/to/slangc
```

## Tests and tools

| Option | What it does |
| --- | --- |
| `--test` | Deterministic physics self-test. No GPU and no audio. Exits non-zero on failure. |
| `--course ID` | Starts on, or tests, that mountain: `halden`, `grindelwald`, `ladole`, `bruson`, `saasblue`, `saasblack`, `zermatt`, `lantern`, `amberwood`, `gulch`, `scrapyard`, `moonpipe`, `skyhook`, `powderbirch`, `ravenspines`, `cedarchute`, `larchbends`, `longnight`, `schistribs`. |
| `--test-modes` | The same for races, slalom, practice, checkpoint, knockout and the four kinds of snow, on the course given. |
| `--mode NAME`, `--snow N` | `score`, `race`, `trial`, `slalom`, `practice`, `freeride`, `checkpoint`, `knockout` or, for `--ride-bench`, `tour`; and 0 natural, 1 powder, 2 icy, 3 slush. |
| `--proof-modes DIR` | Pictures of every mode and its screens. |
| `--test-lessons` | A scripted rider passes every lesson, doing nothing passes none, and progress is kept. |
| `--test-options` | Checks the settings, their saved form and the key bindings. |
| `--test-kit` | Riders, boards, stats and the career: that the plain kit rides as before, that each board and stat does what it says, that no board wins everywhere, that points are paid once and saves come back. |
| `--proof-kit DIR` | Pictures of the title, the rider and board chooser, the stats, the career and a career result. |
| `--proof-options DIR`, `--proof-tricks DIR`, `--proof-life DIR` | Pictures of the options, the grabs and presses, and the life on the mountain. |
| `--proof-voice FILE.wav` | Plays every line of the announcer over the game's sound, in silence, with lengths and levels. |
| `--test-bots` | Rides each course with bots that try to cheat, and with careful and careless ones. Fails if an exploit pays. |
| `--proof-voice FILE.wav` | Every line of the announcer, over a ride. |
| `--weather N`, `--pad` | 0 clear, 1 cloud, 2 snowfall, 3 storm; and controller buttons in the pictures. |
| `--proof-music FILE.wav` | Plays the music folder under a ride, in silence, and writes what would be heard. |
| `--proof DIR` | Writes offscreen PNG frames of the real game to `DIR`, then GPU timings on stderr. |
| `--bench`, `--bench-hd`, `--bench-4k` | 360 live-paced ticks down the course with no window, at 1920x1080 for `--bench-hd` and 3840x2160 for `--bench-4k`. |
| `--ride-bench N` | Rides for N seconds in a window and reports presentation times. Add `--fullscreen` for full screen, or `--behind` to stay under other windows and off the keyboard. |
| `--highlight FILE.mp4 [--vertical]` | Renders the winning trick from a deterministic descent. |
| `--dlss N` | 0 off, 1 DLAA, 2 Quality, 3 Balanced, 4 Performance, 5 Ultra performance. |
| `--framegen 0\|1` | Frame generation in the window. |
| `--stats` | Plays, with frame rate, GPU time and internal resolution on stderr every two seconds. |
| `--tier N` | Holds one quality tier, from 0 (finest) to 8 (lightest). |

## How it is put together

| File | What it does | Mac file it follows |
| --- | --- | --- |
| `Game.cpp` | The window, the game's states, the offline modes, and settings | `src/Game.mm` |
| `Gpu.h` | Vulkan 1.3, under the Metal names the renderer uses | None. It stands in for Metal. |
| `Renderer.h` | Launch bakes, per-frame culling and encoding, adaptive resolution, and the DLSS path | `src/Renderer.h` |
| `Dlss.h` | DLSS, Frame Generation and Reflex through NVIDIA Streamline | None. New on Windows. |
| `UI.h` | Titles, HUD, pause and results | `src/UI.h` |
| `Options.h`, `Photo.h` | The options and their pages; the free camera | New |
| `Voice.h` | The announcer: the lines in `voice`, and when each may be said | New |
| `Music.h` | The music folder: decoding, crossfades and loudness | New |
| `Font.h` | Lettering, with Jost and Nunito Sans | `src/UI.h` and `src/Renderer.h` |
| `Wasapi.h` | Sound output at 48 kHz stereo | `src/SnowAudio.h` |
| `Movie.h` | H.264 and AAC export through Media Foundation | `src/Movie.h` |
| `FilmExport.h` | Offline render of a replay clip | `src/FilmExport.h` |
| `../src/Field.h` | Rivals, ghost, medals and the tour | new |
| `../src/Scenery.h` | Nets, flags, piste markers and the crowd | new |
| `Voice.h` | The announcer | New |
| `Bots.h` | Riders for the tests | New |
| `../src/Dressing.h` | Signs, banners, fences and everything else beside the run | new |
| `../src/Soundscape.h` | What the mountain sounds like from where you are | new |
| `../src/Goals.h` | The goals of each mountain, and the snowmen, letters and markers for them | new |
| `../src/Life.h` | Chairlift, animals, birds, people and machines | new |
| `Pads.h` | Xbox pads through XInput, and DualShock 4 and DualSense through raw HID | `src/Controller.h` and `src/ControllerHaptics.h` |
| `Compat.h` | Win32 headers, in an order that keeps the short names in `Shared.metal` clear of the system's | None |
| `tools/shaders.py` | Translates the Metal shaders to Slang, then to SPIR-V in `Shaders.inc` | `src/Shared.metal` and `src/Shaders.metal` |
| `build.sh` | Builds `Downhill.exe` with MinGW-w64 | None |

## Mountains

Halden East Face is generated by the program, as in the original. Every other mountain is a pair of files in `courses`, beside the game. See [TRACKS.md](../TRACKS.md) for how to make one.

## Known limits

- Replays show your rider alone, without the rivals.
- `--test-bots` compares whole rides by machine riders, and one ride's score swings a lot with the gates and jumps it happens to meet. The ride checks pass on all twenty-one maps and the rule checks on all but one, where a tidy rider can go out early in one knockout on Pipeworks Gulch. Some of these balance bars still miss: what switch stance is worth, a few gold targets, and how close a middling rider finishes.
- A flag that has been knocked down keeps the faint shadow it cast when it stood.
- There is no vibration on PlayStation pads. Vibration works through XInput pads only.
- Futura and Avenir Next are replaced by Jost and Nunito Sans. Both are under the Open Font License.
- With Frame Generation on, vsync is off. The frame rate is capped just under the display's rate instead.
- Saving replays needs the Media Feature Pack on Windows N. The game still starts without it.
- Controllers have been checked only with synthetic input reports, not with real hardware.
