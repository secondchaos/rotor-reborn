# Progress

## Overall: ~40 %

### Done
- Disc analysis: ISO-9660, DATA.CAT catalog, WAD container and record types
- Extractor (`rcsc-extract`, also built into the game: `--extract`, drag & drop)
- Decoders: textures, pictures, meshes (incl. blend modes, mirrored U),
  terrain height/color map, object placements, fonts, sprites, texts
- Renderer: terrain, objects, helicopter with spinning rotors, shadow,
  subtractive/translucent blending, debug lines; HUD with original fonts
- Flight model after the original (engine lag, lift, cyclic authority,
  vaning, drags, hover softening, auto-level, ground contact, strikes,
  envelope, level locks)
- Camera: walking/standing pilot, close chase, loose follow, side-step,
  target lag with dead-band, floor and bounds clamps
- Input: SDL game controllers (hot plug), keyboard, bindings with deadzone,
  sensitivity, invert; controller menu with rebinding and save
- Menus: title, level select (training / missions / fun flight), options,
  controls, pause; progress (medals) saved
- Generic mission rules (hover, landing, fly-through, pop/shoot, end pad),
  crash handling as in the original
- Tests: 34 unit/integration tests

### In progress
- Render interpolation for the 25 Hz simulation

### Open
- Sound effects and music (HBNS banks, sequences, XA audio)
- Object animations (balloons, rings, birds, ...), effects (dust, smoke, splash)
- Mission specifics per level (training grades, landing scores, slalom laps, barn)
- Loading pictures and menu presentation closer to the original
- Helicopter selection
- Emulator comparison of frame rate and flight feel

### Known issues / risks
- The original's physics rate varies with render load; 25 Hz is assumed.
- Mission logic is reconstructed from data, not from the original code.
