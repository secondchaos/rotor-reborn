# Progress

## Overall: ~92 % (feature complete for single player; refinement items below)

### Done
- Disc analysis: ISO-9660, DATA.CAT catalog, WAD container and record types
- Extractor (`rotorreborn-extract`, also built into the game: `--extract`, drag & drop)
- Decoders: textures, pictures, meshes (blend modes, mirrored U), terrain,
  object placements, fonts, sprites, texts, PSX ADPCM sound banks and music
- Renderer: terrain, objects (multi-mesh: flip book frames, target markers,
  burst effects, parts), helicopter with spinning rotors and blur discs,
  shadow, subtractive/additive blending like the PSX, optional 320×240 retro
  mode, debug lines; HUD with original fonts and sprites
- Flight model after the original (engine lag, lift, cyclic authority,
  vaning, drags, hover softening, auto-level, ground contact, rotor strikes,
  envelope, level locks), 25 Hz fixed step with render interpolation
- Camera: walking/standing pilot, close chase, loose follow, side-step,
  target lag with dead-band, floor and bounds clamps
- Input: SDL game controllers (hot plug), keyboard; bindings with deadzone,
  sensitivity, invert; controller menu with rebinding, presets, save, reset
- Audio: engine loops following the rpm, landing/crash/target sounds, level
  and menu music
- Menus: legal screen, title with 3D helicopter, level select, options
  (fullscreen, vsync, retro mode, volumes), helicopter selection with preview,
  controls, pause; loading pictures; progress (medals) saved
- Missions: hover (random pads), landing pads in order with start/end flags,
  fly-through courses in order (checkpoints, gates), pop/shoot targets,
  flight school lessons 1–4 (match the instructor, uncover tiles) with grades
- Effects: rotor wash dust, exhaust smoke, sparks, crash wreckage
- Tests: 39 unit/integration tests; ASan/UBSan clean; all 46 levels run
- Install rules, desktop entry, `run.sh`

- Fuel model with gauge and bonus (approximated consumption), multi-hit animal targets
- Emulator measurements (docs/ORIGINAL_MEASUREMENTS.md) confirm 25 Hz, x^4
  curve, drags, engine; quantised cyclic and always-on auto level adopted
- Mission script analysis (docs/MISSION_SCRIPTS.md): hover/landing/ring
  scoring, lesson grades, bonuses, earnings goal, goal posts, barn

### Open
- Exact original stunt tracker (own definition used)
- Object animations driven by scripts (birds, tractor, rotating parts)
- (done) original demo replay; 2 players as hot seat (own decision)
- Physics tuning once measurements are available

### Known issues / risks
- The original's physics rate varies with render load; 25 Hz is assumed.
- Mission rules are reconstructed; some details may differ from the original.
