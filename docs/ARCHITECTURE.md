# Architecture

## Goals that shaped the design

1. **Faithful flight feel.** The flight model and the camera follow the
   behaviour reconstructed from the original (docs/PHYSICS.md,
   docs/CAMERA_AND_INPUT.md). Both run with a fixed time step, independent of
   the display rate.
2. **No original data in the repository.** The game reads the original file
   formats directly from a local extraction of the user's disc. There is no
   conversion step and no generated asset package.
3. **Readable code.** Small modules, plain classes, no clever templates.
   Pure logic (formats, physics, input mapping, rules) lives in a library
   without SDL/OpenGL so that it can be unit tested.

## Libraries

| Library | Why |
|---|---|
| SDL2 | window, OpenGL context, keyboard, game controllers (SDL_GameController database covers Xbox/PlayStation/most pads), audio output, message boxes |
| OpenGL 3.3 core | rendering; on Linux libGL exports all core entry points, so no loader library is needed |
| (none else) | math, INI files, test framework and all decoders are small and written for the project |

## Modules

```
src/
  core/       app shell (window, main loop, screen stack), math, logging,
              paths (XDG), INI files, settings
  assets/     disc image reader (BIN/CUE, ISO-9660), DATA.CAT catalog,
              extractor, WAD container, textures/pictures, meshes, level data
  physics/    helicopter flight model, static collision (floors, obstacles)
  input/      device independent bindings + mapper (testable),
              SDL input system (hot plug, rebinding capture, test scripts)
  game/       level catalog, world (objects + helicopter model), camera,
              missions/rules, game session (gameplay screen), progress
  rendering/  OpenGL renderer (scene, terrain, debug lines), HUD/2D renderer
              with the original fonts, texture/mesh caches
  audio/      software mixer (SDL audio), level sounds
  ui/         menu widget, title/level select/options, controller menu
tools/        rotorreborn-extract (stand-alone extractor), rotorreborn-wadinfo (dev tool)
tests/        unit + integration tests (own mini framework)
```

`rcsc_core` (static library) contains `core` (except the app shell), `assets`,
`physics`, `input/input_bindings`, and the rule parts of `game`. The game
executable adds rendering, audio, SDL input and UI. The extractor only links
the core library.

## Main loop and timing

`App::run` uses a fixed simulation step (`kSimulationHz`) with an
accumulator: input is sampled, the top screen's `update()` runs once per step,
and every display frame renders the screen stack. The original advances its
physics once per rendered frame; on PAL hardware full 3D scenes run at 25 Hz,
which is the chosen fixed rate (see CAMERA_AND_INPUT.md §1). Real-time clocks
of the original (50 ticks/s) are expressed in seconds.

## Coordinates

The original convention is kept everywhere in game code: +X right, **+Y
down**, +Z forward (nose of the helicopter), units as in the level files,
angles in PSX units (4096 = full turn) where the original used them. Models
are stored at 8× scale (`kModelScale = 1/8`). Only the renderer converts to
OpenGL's convention, by a 180° rotation about X, so nothing is mirrored.

## Screens

A stack of `Screen` objects (title, level select, options, controller menu,
gameplay, pause overlay). Screen changes are queued and applied between
simulation steps so a screen can safely replace itself.

## Persistence

* Settings and bindings: `~/.config/rotorreborn/settings.ini`
* Progress (medals/best times): `~/.local/share/rotorreborn/progress.ini`
* Game data: `~/.local/share/rotorreborn/gamedata` (`RCSC_DATA_DIR` overrides)

## Testing

`rcsc_tests` covers math, INI, file decoders with synthetic data, the flight
model (lift, spool-up, hover, control directions, auto-level, strikes, locks),
input mapping and collision. If extracted game data exists, integration tests
load every level. The game has `--screenshot/--frames/--camera/--script`
options for automated visual checks.
