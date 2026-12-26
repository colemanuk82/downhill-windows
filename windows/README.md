# Downhill for Windows

This is the Windows version of [Downhill](https://github.com/ethanplusai/downhill), the backcountry snowboarding game by [ethanplusai](https://github.com/ethanplusai). The port was vibecoded by Claude. The ride, the course, the rider, the replays and the sound come from the Mac game's files in `../src`. This folder holds the Windows side. For the game itself, see the [main README](../README.md).

## What you need

- Windows 10 (version 2004) or Windows 11.
- A graphics card and driver with **Vulkan 1.3**. If the game says it needs Vulkan 1.3, update the driver.
- **DLSS** needs a GeForce RTX card.
- **Frame Generation** needs a GeForce RTX 40 series card or later, with hardware GPU scheduling switched on, and the NVIDIA files below.

DLSS and Frame Generation go through NVIDIA Streamline 2.10. Its DLLs are NVIDIA's, not this repository's. The setup brings them; for a game you build yourself, put these beside `Downhill.exe`:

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

## Installing and updating

Run `Downhill-Setup-<version>.exe` from the [latest release](https://github.com/colemanuk82/downhill-windows/releases/latest). It installs for the current user in `%LOCALAPPDATA%\Programs\Downhill`, or a folder of your choice, with no administrator rights. It is not signed, so Windows may show a SmartScreen notice (**More info**, **Run anyway**). The game needs a graphics driver with Vulkan 1.3.

Uninstall from Windows' Installed apps. Only the files the setup put there are removed: songs and courses you added stay, and so do your saves unless you tick the box to remove them.

**Updates.** With the menu up, the game asks `api.github.com` for this repository's latest release, at most once every 12 hours. Nothing about you or your PC is sent beyond what any web request carries (your address, and `Downhill/<version>` as the program's name). If there is a newer version a card offers **Update now**, **Later** or **Skip this version**. Nothing is downloaded without a yes. The setup file must come from this repository's releases over HTTPS and match the SHA-256 GitHub gives for it (or the one in the release's `SHA256SUMS.txt`); then it runs silently over the game's folder and starts the new version. A folder that was never installed by the setup is updated in place and gets no shortcuts or uninstaller. Turn checks off, or check straight away, in **Options, Display**. No test or proof mode ever asks.

Setup switches: `/S` silent, `/D=folder` (last, no quotes), `/NODESKTOP`, `/UPDATE` and `/RESTART` (used by the updater).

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

## The setup, and making a release

The version is in one place, `windows/Version.h`. The tools are in `windows/installer`; they need Python 3 and [NSIS](https://nsis.sourceforge.io) 3 (`apt install nsis`).

1. Put the new number in `Version.h`, finish `windows/installer/notes-<version>.md` and commit.
2. Build: `VULKAN_HEADERS=... windows/build.sh build/windows`, and run the tests.
3. Gather what goes in (the DLLs from the folder the game runs from, the songs from the owner's `music` folder):

   ```sh
   python3 windows/installer/stage.py --build build/windows --dlls DLLS --songs MUSIC --out build/stage
   ```

   It stops if anything the game needs is missing, and prints the sizes. `--no-songs` leaves the soundtrack out (and the setup then removes an old `music.dat`). Only songs listed in [MUSIC.md](MUSIC.md) are packed; `music.dat` never goes into git.
4. `windows/installer/build.sh build/stage build/release` makes `Downhill-Setup-<version>.exe` and `maps-<version>.txt`. Keep the latter.
5. If no mountain has changed since an earlier version, also make the small update, which leaves out the mountains (and the soundtrack, if it is the same):

   ```sh
   windows/installer/build.sh build/stage build/release --update-from 1.0.0 --from-manifest maps-1.0.0.txt
   ```
6. Try the setup on a spare folder. Then tag `v<version>`, make the GitHub release with the notes, and attach the setup (and the update). Do not mark it as a pre-release or the game will not see it. GitHub records each file's SHA-256 itself; a `SHA256SUMS.txt` may be attached as well.

A file a new version no longer has goes in `windows/installer/retired.txt`, so that the setup removes it.

## Tests and tools

| Option | What it does |
| --- | --- |
| `--test` | Deterministic physics self-test. No GPU and no audio. Exits non-zero on failure. |
| `--course ID` | Starts on, or tests, that mountain: `halden`, `grindelwald`, `ladole`, `bruson`, `saasblue`, `saasblack`, `zermatt`, `lantern`, `amberwood`, `gulch`, `scrapyard`, `moonpipe`, `skyhook`, `powderbirch`, `ravenspines`, `cedarchute`, `larchbends`, `longnight`, `schistribs`. |
| `--test-modes` | The same for races, slalom, practice, checkpoint, knockout and the four kinds of snow, on the course given. |
| `--mode NAME`, `--snow N` | `score`, `race`, `trial`, `slalom`, `practice`, `freeride`, `checkpoint`, `knockout` or, for `--ride-bench`, `tour`; and 0 natural, 1 powder, 2 icy, 3 slush. |
| `--proof-modes DIR` | Pictures of every mode and its screens. |
| `--test-lessons` | A scripted rider passes every lesson, doing nothing passes none, and progress is kept. |
| `--version` | Says which version this is. |
| `--test-update` | The updater without the web: versions, GitHub's answers, hosts, digests and the whole round with a made-up release. With a folder holding `latest.json` and its files it fetches from there, and `--apply` runs that setup over the game's folder (test copies only). |
| `--test-options` | Checks the settings, their saved form and the key bindings. |
| `--test-kit` | Riders, boards, stats and the career: that the plain kit rides as before, that each board and stat does what it says, that no board wins everywhere, that points are paid once and saves come back. |
| `--proof-kit DIR` | Pictures of the title, the rider and board chooser, the stats, the career and a career result. |
| `--proof-options DIR`, `--proof-tricks DIR`, `--proof-life DIR` | Pictures of the options, the grabs and presses, and the life on the mountain. |
| `--proof-voice FILE.wav` | Plays every line of the announcer over the game's sound, in silence, with lengths and levels. |
| `--test-bots` | Rides each course with bots that try to cheat, and with careful and careless ones. Fails if an exploit pays. |
| `--proof-voice FILE.wav` | Every line of the announcer, over a ride. |
| `--weather N`, `--pad` | 0 clear, 1 cloud, 2 snowfall, 3 storm; and controller buttons in the pictures. |
| `--proof-music FILE.wav` | Plays the music folder under a ride, in silence, and writes what would be heard. |
| `--proof-reel DIR` | Frames of a ride with the HUD on, for the README's moving picture. |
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
| `Update.h`, `UpdateCard.h`, `Version.h` | New versions from GitHub releases, and the card that offers them | New |
| `installer/`, `tools/musicpack.py` | The setup program and the packed soundtrack | New |
| `Gpu.h` | Vulkan 1.3, under the Metal names the renderer uses | None. It stands in for Metal. |
| `Renderer.h` | Launch bakes, per-frame culling and encoding, adaptive resolution, and the DLSS path | `src/Renderer.h` |
| `Dlss.h` | DLSS, Frame Generation and Reflex through NVIDIA Streamline | None. New on Windows. |
| `UI.h` | Titles, HUD, pause and results | `src/UI.h` |
| `Options.h`, `Photo.h` | The options and their pages; the free camera | New |
| `Voice.h` | The announcers: the lines in `voice` and `voice/her`, who says them and when | New |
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
