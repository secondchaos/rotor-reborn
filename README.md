# R/C Stunt Copter Reborn

A native Linux reimplementation of the PlayStation game **R/C Stunt Copter**
(1999), written from scratch in C++20 with SDL2 and OpenGL 3.3.

> **This is an independent fan project.** It is not affiliated with, endorsed
> by or connected to the original developers or publishers or any rights
> holder of *R/C Stunt Copter*. All trademarks belong to their owners.
>
> The repository contains **no original game data and no original code**. To
> play you need your own copy of the original PlayStation disc; the game data
> is read locally from your disc image.

## Status

Playable from start to finish in single player: all 46 levels (flight
school, missions, fun flight) with the original textures, models, sounds and
music; flight model reconstructed from the original and checked against
measurements of the running game; original camera modes; mission rules,
scoring and medals after an analysis of the original level scripts; full
controller configuration. Some details are approximations, see
[docs/PROGRESS.md](docs/PROGRESS.md) and [docs/GAME_MECHANICS.md](docs/GAME_MECHANICS.md).

## Building

Requirements (Ubuntu / Linux Mint package names):

```sh
sudo apt install build-essential cmake pkg-config libsdl2-dev libgl1-mesa-dev
```

Build:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build        # unit tests
```

Optional sanitizer build: `cmake -S . -B build-asan -DRCSC_SANITIZE=ON`.

Quick start without remembering the commands: `./run.sh` builds a release
version (into `build-release/`) on first use and starts the game; options are
passed through (`./run.sh --level trn1`).

Installation for the current user (binary, extractor, desktop entry):

```sh
cmake --install build --prefix ~/.local
```

## Providing the game data

You need a 1:1 image of **your own** original disc (`.cue` + `.bin`,
MODE2/2352). The German PAL version (SLES-02140) is the reference; other
versions may work. Nothing of the original is part of this repository.

On the first start without game data the game looks for a disc image by
itself and extracts it (progress bar). Searched places, in this order:
`$RCSC_DISC_IMAGE`, the current directory, the directory of the executable and
its parent, `~`, `~/Downloads`, `~/Games` (`.cue` preferred, then `.bin`/`.iso`).
So the simplest way is to put the image next to the game (e.g. into the
repository folder; it is ignored by git) and start it.

Alternatives:

* drag & drop the `.cue` file onto the game window,
* `./build/rcstuntcopter --extract path/to/image.cue`,
* the stand-alone tool `./build/rcsc-extract path/to/image.cue [output-dir]`.

The files are copied unchanged to `~/.local/share/rcstuntcopter/gamedata`
(override with `RCSC_DATA_DIR` or `--data <dir>`). If no image is found the
game shows what to do.

## Playing

```sh
./build/rcstuntcopter                 # title menu
./build/rcstuntcopter --level hov1    # jump directly into a level
./build/rcstuntcopter --help          # all options
```

### Default controls

The original requires an analog controller. The default layout matches the
original game: **left stick = cyclic** (fly forward/back/left/right),
**right stick = throttle (up/down) and tail rotor (left/right)**. The
alternative layout of the original ("flipped") can be selected in the
controller menu.

| Function | Gamepad (Xbox / PlayStation) | Keyboard |
|---|---|---|
| Throttle / collective | right stick Y | W / S |
| Tail rotor (yaw) | right stick X | A / D |
| Cyclic | left stick | arrow keys |
| Change camera | Back / Select | C |
| Camera side-step | LB / L1, RB / R1 | Q / E |
| Stunt mode (where allowed) | LT / L2 | T |
| Fire (shooting levels) | RT / R2 | Space |
| Pause | Start | P |
| Confirm / back | A / Cross, Y / Triangle | Return / Escape |
| Restart attempt | B / Circle | R |
| Auto level on/off (extra) | – | L |
| Debug overlay | – | F3 |
| Fullscreen | – | F11 / Alt+Return |

Everything can be changed in *Steuerung* (controls menu): rebind buttons and
axes, invert axes, adjust deadzones and sensitivity, restore the defaults.
Settings are stored in `~/.config/rcstuntcopter/settings.ini`.

## Documentation

* [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) – code structure and design decisions
* [docs/REVERSE_ENGINEERING.md](docs/REVERSE_ENGINEERING.md) – disc and file formats
* [docs/PHYSICS.md](docs/PHYSICS.md) – the original flight model (behavioural specification)
* [docs/CAMERA_AND_INPUT.md](docs/CAMERA_AND_INPUT.md) – timing, buttons, camera, crash handling
* [docs/GAME_MECHANICS.md](docs/GAME_MECHANICS.md) – levels, missions, scoring
* [docs/MISSION_SCRIPTS.md](docs/MISSION_SCRIPTS.md) – behaviour of the original mission scripts
* [docs/REPLAY_FORMAT.md](docs/REPLAY_FORMAT.md) – demo replay format
* [docs/ORIGINAL_MEASUREMENTS.md](docs/ORIGINAL_MEASUREMENTS.md) – flight model measured in the running original
* [docs/PROGRESS.md](docs/PROGRESS.md) – status and open tasks

## What is original, what is new

| Part | Origin |
|---|---|
| All C++ source code, build files, documentation | written for this project |
| Flight model, camera, mission rules | re-implemented from analysed behaviour (no code copied) |
| Textures, models, level layouts, fonts, pictures, sounds | **read at run time from the user's own disc image**, never stored in this repository |

## License

The source code of this project is licensed under the GNU General Public
License v3.0 or later (see [LICENSE](LICENSE)). The license does not cover
the original game data, which remains the property of its rights holders.
