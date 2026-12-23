# Contributing to Downhill

Start with [Build and play](README.md#build-and-play). The build uses Apple’s SDKs and generates the icon locally. You can change the game without installing a game engine or downloading an asset pack.

## Pick a change

- For a new jump, start with `KICKS` in [World.h](src/World.h). Check the approach, takeoff and landing from both the chase and replay cameras.
- For board feel, use `boardSnow` in [Sim.h](src/Sim.h). The CPU and renderer share the surface description in [Shared.metal](src/Shared.metal). Check the same turn in powder and on glaze.
- For replay framing, see `Director` in [Replay.h](src/Replay.h). The [automated highlight](#export-a-test-ride) lets you compare the same ride in both orientations.

The [course](src/World.h) supplies the line and obstacles. [Game.mm](src/Game.mm) coordinates the Mac window and frame loop. [Controller.h](src/Controller.h) maps gamepad events to riding and menu actions, and [UI.h](src/UI.h) draws the menus and score. [Rider.h](src/Rider.h), [Renderer.h](src/Renderer.h) and [Shaders.metal](src/Shaders.metal) draw the rider, powder and mountain.

## Test your change

Run `./scripts/test.sh` from the repository root. For graphics or replay changes, run the graphics suite with a fresh output folder.

```sh
frames="$(mktemp -d "${TMPDIR:-/tmp}/downhill-frames.XXXXXXXX")"
./scripts/test.sh --graphics "$frames"
open "$frames"
```

For a change to the rider or snow, inspect the two carve shots and the replay landing. Check that the board contacts the snow, the track stops at takeoff and spray follows the edge.

Each command builds in a temporary folder. To test a specific bundle, set `DOWNHILL_APP` to its absolute path. The suite checks the signature and license, physics, flips, scoring, recovery, finish, replay continuity, controller inputs and offline sound. The graphics run also checks the movie writer, including cancellation and overwrite protection. Its screenshots wait for the GPU between frames, so use a separate benchmark for frame pacing.

## Export a test ride

Run [the build script](README.md#build-and-play) first. These commands send the same automated descent through the in-game director in both orientations. Choose unused filenames.

```sh
game=build/Downhill.app/Contents/MacOS/Downhill
"$game" --highlight "${TMPDIR:-/tmp}/halden-wide.mp4"
"$game" --highlight "${TMPDIR:-/tmp}/halden-vertical.mp4" --vertical
```

[FilmExport.h](src/FilmExport.h) renders each camera angle and mixes the audio. [Movie.h](src/Movie.h) writes H.264 video and AAC sound.

## Check performance

```sh
game=build/Downhill.app/Contents/MacOS/Downhill
"$game" --ride-bench 15 --fullscreen
"$game" --bench-hd
"$game" --stats
```

- Keep the first run in front. It rides for 15 seconds, muted, and exits without saving a score. After the first second it measures Metal presentation times, including median and 95th percentile intervals and gaps over 25 ms.
- The second command times six one-second sections offscreen at 1920×1080. Use `--bench` for 1600×900. Compare results with the same background load. A submitted frame can miss a display refresh.
- The last command starts a normal game and logs submission rate, GPU time and resolution. Add `--adaptive` to allow automatic quality changes or `--tier 0` for maximum detail. At 16:9, Adaptive HD targets 1280×720 through 1920×1080, capped by the window. The HUD stays at display resolution.

## Send a pull request

Fork the repository and create a branch for one change. Describe what riders will notice, which tests you ran and any hardware you could not check. For visible changes, attach a before and after image or a short clip. Keep generated apps, test frames and movies out of the source tree.

For a bug, include your Mac chip, macOS version, input device, graphics setting and the nearest gate or named drop. For a frame-rate report, include the resolution shown by **Command + I** and mention any other GPU-heavy apps running. Remove personal paths and account details from logs before posting.
