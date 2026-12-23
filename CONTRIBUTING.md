# Contributing to Downhill

Start with [Build and play](README.md#build-and-play). The build uses Apple’s SDKs and generates the icon locally. You can change the game without installing a game engine or downloading an asset pack.

## Pick a change

- For a new jump, start with `KICKS` in [World.h](src/World.h). Check the approach, takeoff and landing from both the chase and replay cameras.
- For board feel, use `boardSnow` in [Sim.h](src/Sim.h). The CPU and renderer share the surface description in [Shared.metal](src/Shared.metal). Check the same turn in powder and on glaze.
- For replay framing, see `Director` in [Replay.h](src/Replay.h). The [automated highlight](README.md#verify) lets you compare the same ride in both orientations.

## Test your change

Run `./scripts/test.sh` from the repository root. For graphics or replay changes, run the graphics suite with a fresh output folder.

```sh
frames="$(mktemp -d "${TMPDIR:-/tmp}/downhill-frames.XXXXXXXX")"
./scripts/test.sh --graphics "$frames"
open "$frames"
```

For a change to the rider or snow, inspect the two carve shots and the replay landing. Check that the board contacts the snow, the track stops at takeoff and spray follows the edge.

## Send a pull request

Fork the repository and create a branch for one change. Describe what riders will notice, which tests you ran and any hardware you could not check. For visible changes, attach a before and after image or a short clip. Keep generated apps, test frames and movies out of the source tree.

For a bug, include your Mac chip, macOS version, input device, graphics setting and the nearest gate or named drop. For a frame-rate report, include the resolution shown by **Command + I** and mention any other GPU-heavy apps running. Remove personal paths and account details from logs before posting.
