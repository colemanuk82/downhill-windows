# Downhill

Carve through the trees on Halden East Face, land a backflip and watch your best trick from four camera angles. A clean run takes just over a minute, with 21 gates and a 586-metre drop over 1.42 km.

![Downhill title screen above the valley on Halden East Face](docs/ride.jpg)

[Build and play](#build-and-play) · [Controls](#first-descent) · [Replays](#watch-and-save-a-highlight) · [Contribute](CONTRIBUTING.md) · [MIT license](LICENSE)

## Build and play

**Apple silicon Mac · macOS 14 or newer · Xcode or the Command Line Tools**

Downhill is a native, single-player game built with Objective-C++ and Metal. The mountain, rider and sound are generated locally. If you need Apple's developer tools, run `xcode-select --install` and let the installation finish first.

```sh
mkdir -p "$HOME/Projects"
cd "$HOME/Projects"
git clone https://github.com/ethanplusai/downhill.git
cd downhill
./scripts/build.sh
open build/Downhill.app
```

Press **Return** on the keyboard, **A** on Xbox or **Cross** on PlayStation to start.

The script creates a locally signed app for your Mac. To rebuild without overwriting a previous app, pass a new destination such as `./scripts/build.sh build/second-run`. These builds use ad hoc signing and have no distribution signature or notarization.

The game runs offline. Your best score, run time and preferences stay on your Mac. The current highlight stays in memory until you restart or quit. Only [saving an MP4](#watch-and-save-a-highlight) writes a movie to disk.

## First descent

Gravity gets you moving. Use short taps to aim for the gap between each pair of blue flags. Try to finish cleanly before going for spins.

At **gate 8**, pick the **gold flags on the left** for the taller jump or the **blue flags on the right** for speed. Either route continues your streak. The gap between the two pairs misses the gate. Both lines meet again before gate 9.

Start edging early where the surface shines blue. The board will slide sideways farther on glaze. Fresh snow looks softer and piles up beside the cut. Keep the base flat for speed or dig the edge in to throw a fan of snow.

| Control | On snow | In the air |
| --- | --- | --- |
| Left / Right or A / D | Carve | Spin, then release to line up the board |
| Up or W | Tuck for speed | |
| Down or S | Brake for a tighter turn | |
| Space | Hold to crouch, release at the lip to jump | Hold again for a melon grab |
| Z / X | | Backflip / frontflip |

For your first flip, aim straight at **Windlip**, the drop after the first kicker. Tap **Z** just after takeoff and watch for the board to come back under you. Hold the key for another rotation on a big drop. A late flip can end in a fall. Once you're landing cleanly, add a grab or a spin.

![A backflip above Windlip](docs/flip.jpg)

Press **Esc** for pause and controls, **R** to restart, **M** to mute, and **Control + Command + F** for full screen. Press **Return** on the results screen to ride again.

The game starts in **Maximum Detail** (**Command + 2**) and targets 60 fps. It keeps the full shaders, snow detail, shadows and 4× multisampling even when the GPU is busy. For best performance, use full screen and let other GPU-heavy work finish. [Game Mode on Mac](https://support.apple.com/en-us/105118) can prioritize the game and improve Bluetooth responsiveness. **Adaptive HD** (**Command + 1**) lets you trade detail for speed when needed. Use **Command + I** to show the measured display rate and internal resolution during play. The counter starts after one second. **Command + J** hides or restores the riding HUD without hiding the pause menu.

Every two consecutive gates raise the multiplier by 0.5, up to 5×. It applies to tricks too. Repeated hops between gates pay less. Cross the line in under 92 seconds for a time bonus, and finish without a fall or recovery for 2,000 more points. The game remembers your highest score, its run time and your sound setting on this Mac.

## Controller

Pair a compatible controller in **System Settings > Bluetooth**, or connect it by USB if macOS supports that controller over a cable. Downhill picks up Xbox, DualShock 4, DualSense and other macOS extended gamepads before or during a run. The on-screen controls follow the device you use.

| Xbox | PlayStation | Action |
| --- | --- | --- |
| Left stick or D-pad | Left stick or D-pad | Carve or spin left and right. Release to straighten out. |
| RT / LT | R2 / L2 | Squeeze to tuck / brake. D-pad up / down gives full pressure. |
| A | Cross | Start or ride again. Hold to crouch, release to jump, then hold again to grab. |
| LB / RB | L1 / R1 | Backflip / frontflip. Hold for another rotation if you have enough air. |
| Menu | Options | Pause or resume. |

In the pause menu, move the left stick or D-pad up and down and press **A** or **Cross** to choose an item, including Restart. **B** or **Circle** takes you straight back to the ride. If your active controller disconnects, the game pauses. Reconnect it or resume with **Return**. Supported controllers give a short pulse on landing or impact. Use **Downhill > Controller Vibration** to disable it for this session.

## Watch and save a highlight

![The replay camera catches a landing on Halden East Face](docs/replay.jpg)

After the finish, Downhill cuts to your best clean landing, with slow motion at the apex and touchdown. A clean turn can make the highlight if you stay on the ground. Use **Replay > Play Highlight After Finish** to turn automatic playback off. You can still replay manually.

| Action | Keyboard | Xbox | PlayStation |
| --- | --- | --- | --- |
| Watch the current highlight | V | X | Square |
| Skip playback | Esc | B | Circle |
| Save widescreen from pause or results | E | Y | Triangle |
| Save vertical from pause or results | P | LB + Y | L1 + Triangle |

Watching mid-run pauses your ride. You return to the pause menu with your score and clock intact. A landing needs 1.8 seconds of clean riding afterward to qualify. Save before restarting, since each run starts a new recording.

Saved MP4s appear in **Downloads / Downhill Replays**. Open that folder from **Replay > Show Saved Replays**. Each export renders the recorded ride again at maximum detail in 1920×1080 or 1080×1920 at 30 fps with stereo sound and no HUD. Portrait mode uses its own framing. The game waits while the clip renders. Press **Esc**, **B** or **Circle** to cancel.

## Verify

Run from the repository root. See the [contribution guide](CONTRIBUTING.md) for how to test a change or report a bug.

```sh
./scripts/test.sh
./scripts/test.sh --graphics "$TMPDIR/downhill-frames"
```

Each command builds in a temporary directory and checks the bundled license against this repository. To check an existing build, set `DOWNHILL_APP` to its absolute path. The suite checks the signature, downhill physics, full-body flips and their landings, scoring, crashes, recovery, finish, six scripted rides, 25 seeded input sequences, gamepad mapping and menu behavior with an Apple controller snapshot, and offline stereo audio. The second command also checks movie encoding, cancellation and overwrite protection, then exercises Metal and writes gameplay and replay frames to the specified folder. The renderer waits for the GPU between screenshots, so these timings don't measure the game's interactive frame rate.

To export the same automated ride in both formats, choose unused filenames.

```sh
build/Downhill.app/Contents/MacOS/Downhill --highlight "$TMPDIR/halden-wide.mp4"
build/Downhill.app/Contents/MacOS/Downhill --highlight "$TMPDIR/halden-vertical.mp4" --vertical
```

For a display test, keep the game in front while it rides automatically. The first command runs a muted 15-second ride, ignores the first second of riding, reports Metal presentation timestamps and exits without saving a score. It prints average fps, median and 95th percentile frame intervals, and a count of gaps over 25 ms. The second command times six one-second sections offscreen at 1920×1080. The last command starts normal play with submission rate, GPU time and resolution logged to Terminal.

```sh
build/Downhill.app/Contents/MacOS/Downhill --ride-bench 15 --fullscreen
build/Downhill.app/Contents/MacOS/Downhill --bench-hd
build/Downhill.app/Contents/MacOS/Downhill --stats
```

Use `--bench` for the 1600×900 comparison. Add `--adaptive` to enable automatic quality changes or `--tier 0` to explicitly request maximum quality. A submitted frame may still miss a refresh. Compare presentation rates with the same window size and background load, and discard interrupted rides.

## How it works

Downhill started as a snowboard film experiment called Spindrift. Claude Opus 5.6 helped build the original engine and sound. Codex helped turn the study into a playable Mac app and added testing, snow physics and replay tools. The game renders each run in real time from your inputs. The original film and reference images are outside this repository.

- `src/Game.mm` runs the AppKit window, keyboard controls and Metal frame loop. `Controller.h` maps gamepad events to riding and menu actions. `UI.h` draws the menus and score.
- `World.h` builds the terrain, jump profiles, forests and gates. `Sim.h` advances the board at 120 Hz and checks landings, collisions and scoring.
- `Rider.h`, `Renderer.h` and the Metal sources draw the animated rider, powder, tracks and mountain. At 16:9, Adaptive HD targets 1280×720 through 1920×1080, capped by the window size. The HUD stays at display resolution.
- `Shared.metal` describes snow depth, loose snow, ice and groomed areas for both CPU contact and Metal shading.
- `Replay.h` keeps a 12-second rolling window at 120 Hz plus the best clip. It samples the original rider poses, edge cuts and particle emission history independently of the live race clock. `FilmExport.h` and `Movie.h` render the camera edit into a local H.264/AAC file.
- `SnowAudio.h` synthesizes wind, edge scrape, landings and gate sounds in response to each run.

![A hard carve in the lower trees](docs/carve.jpg)

## License

The full project, including the game source, tools, documentation and screenshots, is available under the [MIT License](LICENSE). The build includes a copy at `Downhill.app/Contents/Resources/LICENSE.txt`.
