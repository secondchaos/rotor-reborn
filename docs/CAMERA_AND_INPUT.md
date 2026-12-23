# R/C Stunt Copter (SLES-02140) – Frame timing, buttons, camera, crash & rotor visuals

Behavioural specification from static analysis of `SLES_021.40` (companion to `PHYSICS.md`;
same conventions: 16.16 fixed point, 4096 = 360°, +Y down, addresses are RAM addresses).

---------------------------------------------------------------------------------------------
## 1. Frame timing

### 1.1 Main loop
* Per-frame game tick: `0x80011BC4` (called from the state loop at `0x80013A58`). Order inside the
  tick: misc updates → **chopper physics `0x80017F48`** (once) → **camera `0x8001178C`** (once) →
  HUD / effects / rendering → display swap.
* The calls to `0x8003BEC4/0x8003BEE8` around each stage are only profiling (they read root counter 1);
  they do not throttle anything.
* Display swap (`0x800419EC..0x80041A04`): `0x800412F4` busy-waits until the GPU draw-complete flag
  (set by the DrawSync callback) is raised, then **`VSync(0)`** (`0x8007D69C`, i.e. "wait for the next
  vertical blank"). There is **no `VSync(2)`**, no "wait until N vblanks since last frame" loop and no
  frame-skip/delta-time compensation anywhere in the in-game path.
* Video modes (table `0x80092404`, 0x2C bytes per entry): 320×240 or 256×240, **non-interlaced**,
  single-field frame buffers, PAL.

**Conclusion**: the simulation is stepped **once per rendered frame**, and a frame lasts "render time
rounded up to the next PAL vblank". It is therefore **not a fixed 25 or 50 Hz**: 50 Hz when a frame
renders in < 20 ms, 25 Hz when it takes 20–40 ms, 16.7 Hz beyond. The physics constants contain no
dt, so game speed varies with scene load on real hardware. For a faithful port, **pick a fixed
tick** – 25 Hz matches typical full-3D PAL scenes of this engine (most likely the tuned feel), while
50 Hz is the theoretical maximum. This could not be settled statically; measure in an emulator
(count `0x80017F48` calls per 50 vblanks during flight) to confirm.

### 1.2 Real-time clock (independent of frame rate)
* VBlank callback `0x80039D8C` (installed at `0x80039638`) increments `gp+0x470` (raw vblank count)
  and `gp+0x474 += *(0x8009F26C)` (= 1) every vblank → **50 ticks per second** on PAL.
* Timer objects (`0x80049F84` start, `0x8004A018` elapsed, `0x80049FBC` reset) use this tick, so all
  mission clocks, time limits, cooldowns and the death timer are **real-time** (1 tick = 20 ms).
* Clock formatting `0x8004A070`: `ticks → minutes = t/3000, seconds = (t/50) mod 60,
  hundredths = (t mod 50)·2` → printed with `"%02ld:%02ld.%02ld"` (`0x80064034`).
  The time-limit keys (LEVEL_MAX_TIME_*, TIMEGLD/SLV/BRZ) are not strings in the EXE (read by
  menu/mission overlays); they are compared with these 50 Hz tick timers.
* Frame-counted (not real-time) exceptions: chopper "far away" voice hint every 125 frames
  (`0x80017E6C`, distance > 700 units), landing-sound rate limiter (`gp+0x2DC`).

### 1.3 `0x8009EF9C` (gp+0x2CC)
Decremented by P+0x68 (23.47) every physics frame and **never read** anywhere in the EXE – a dead
accumulator (probably a removed fuel/battery feature). Ignore.

---------------------------------------------------------------------------------------------
## 2. Buttons

### 2.1 Game button word
Raw libpad bytes 2–3 are byte-swapped and inverted, giving the standard layout
(L2 0x0001, R2 0x0002, L1 0x0004, R1 0x0008, △ 0x0010, ○ 0x0020, ✕ 0x0040, □ 0x0080,
Select 0x0100, L3 0x0200, R3 0x0400, Start 0x0800, Up 0x1000, Right 0x2000, Down 0x4000, Left 0x8000).
`0x80041D98` remaps it through a table (`0x8009250C` analog / `0x80092528` digital – identical) into the
game word stored per pad (`0x800BA748`, 0x1C per pad, first word):

| game bit (held) | physical | edge bit (pressed this frame) |
|---|---|---|
| 0x0001 | Up | 0x00010000 |
| 0x0002 | Down | 0x00020000 |
| 0x0004 | Left | 0x00040000 |
| 0x0008 | Right | 0x00080000 |
| 0x0010 | △ | 0x00100000 |
| 0x0020 | ○ | 0x00200000 |
| 0x0040 | ✕ | 0x00400000 |
| 0x0080 | □ | 0x00800000 |
| 0x0100 | **L2** | 0x01000000 |
| 0x0200 | **R2** | 0x02000000 |
| 0x0400 | **L1** | 0x04000000 |
| 0x0800 | **R1** | 0x08000000 |
| 0x1000 | Select | 0x10000000 |
| 0x2000 | Start | 0x20000000 |

Low 16 bits = held, high 16 bits = newly pressed (`held & ~previous`). L3/R3 are not mapped.
With an analog pad in analog mode the real d-pad bits are masked out and **re-synthesised from the
left stick** (centred value beyond ±50 → Left/Right/Up/Down) – used by menus.

### 2.2 In-flight functions
| Function | Button | Where / conditions |
|---|---|---|
| Stunt mode toggle (1↔2) | **L2** (press) | `0x80018D70`; only if level var `STUNT_ENABLE == 1`, not paused, controls enabled |
| Camera cycle | **Select** (press) | main tick `0x80011F6C` → `0x80036114`; disabled if `CAM_CHANGE_FLAG` exists and is 0 |
| Camera side-step ("walk") | **L1 / R1** (held) | `0x800365E0` (§3.4); ignored for pad type 0x55 |
| Shoot | **R2** (press), or **✕** (press) on an analog pad | `0x80018900`, only when level var `SHOOTING == 1` |
| Debug zoom | ✕ + L1/R1 | only if level var `CHOP_DEBUG_ZOOM == 1` (dev feature) |
| Start | pause/menu (generic game state code, not traced in detail); Start/✕ also skip waits (`0x80011180`) |

No in-flight auto-level toggle exists in the EXE (auto-level comes from level var `AUTO_ON` /
flight settings). Restart after a crash is automatic (§5).

### 2.3 Stick layout global `0x800C3B88` = "EuropeFlip"
* Part of the saved settings block at `0x800C3B38` (debug print `"EuropeFlip %ld"`).
* **Default 0** (cleared at `0x8005C834`). Not written by the EXE itself; it is exported through the
  settings pointer table at `0x8009A93C` for the menu overlay (options screen / memory card).
* 0 → throttle on **right stick Y** (linear), yaw right X, cyclic on the left stick.
  1 → throttle on left stick Y (via throttle curve), yaw left X, cyclic on the right stick.
  (Mapping details in `PHYSICS.md` §3.)

### 2.4 Digital pad
The flight input code reads only analog bytes 4–7. If a byte is 0, 1 or 255 (no analog data) it
only triggers the "DUAL ANALOG CONTROLLER EMPFOHLEN" warning. **No d-pad/button → flight-axis
mapping exists**; a digital pad is effectively not supported for flying. (Menu code synthesises
signed stick values from the d-pad, ±128/127, but the flight code doesn't use them.)

---------------------------------------------------------------------------------------------
## 3. Camera system

### 3.1 Data
* 16 camera slots at `0x800AE8C8`, 0x3C bytes each: `+0x00..0x20` view matrix (rows: right, up,
  forward), `+0x24/28/2C` position (16.16), `+0x30` projection distance H (`SetGeomScreen`),
  `+0x34/+0x38` screen centre (320, 96 default).
* Active slot = camera mode `gp+0x3E0` (`0x8009F0B0`). Defaults set at `0x8003620C`: all H = 512,
  centre (320, 96); slot 0 position (−30, 0, −2100); slots 1–3 (0, 500, 0); slot 5 (10240, 0, 10240)
  with H = 1256 and centre (320, 120); slot 6 (0, 0, 10240); slot 10 H = 768; slot 11 H = 512.
  Projection is set once when the mode changes (`0x80035EF0`); **there is no dynamic FOV/zoom in flight.**
* The level keys CAMERA_TETHER, CHOPPER_TETHER, CAMERA_TARGET_TETHER, CAMERA_ANGLE_LAG, ZOOM_*,
  LOOKER_ZOOM_DISTANCE, CIRCLE_CAM_*, CAMERA_n_PERSPECT **are not referenced by this EXE** (no
  strings). Used: CAMERA_DEFAULT, CAMERA_FLOOR, CAM_CHANGE_FLAG, CAM_BIND_XMIN/XMAX/ZMIN/ZMAX,
  CLOSE_CHASE_DIST, FINAL_CAM_POS_*/TAR_*, CAMERA_X/Y/Z_POS, CAMPOS/CAMLOOK (script overrides),
  CHOP_DEBUG_ZOOM.

### 3.2 Modes and cycling
| mode | HUD icon | name used here | Select cycles to |
|---|---|---|---|
| 0 | SPR_WALK_CAM | walking pilot | 1 |
| 1 | SPR_STATCAM | standing pilot | 3 |
| 2 | SPR_CHASECAM_SMOOTH + SPR_CAM_COPTER | loose follow cam | 3 |
| 3 | SPR_CAM_COPTER + SPR_CHASECAM | close chase | 0 |
| 7 | – | final/outro cam | – |
| 8 | – | special (`0x80037B64`) | – |
| 9 | – | attract orbit | – |

On a mode change (`0x80035EF0`): if the new camera is within 400 units of the chopper on X it is shifted
+400 on X (same for Z); in modes 0/1 Y is snapped to floor height; the new mode is written back to
CAMERA_DEFAULT.

### 3.3 Per-frame order (`0x8001178C`)
1. Position update `0x80037440(chopper transform)` – mode-specific (below).
2. Side-step/walk (`0x800365E0`), floor and bounds clamps (`0x80036B6C`, `0x80036984`), debug zoom
   (`0x800373B4`).
3. Aim (`0x80037824`): build a look-at matrix from the camera position towards the look target.

Helpers:
* **Look-at** (`0x80036840`): forward = normalise(target − cam); right = normalise(forward × (0,1,0));
  up = normalise(forward × right); then a 180° roll fix-up (`0x800401BC`, angle 2048).
* `floor_snap`: `cam.y = ground(cam.x,cam.z) − CAMERA_FLOOR` (eye height above the terrain).
* `floor_clamp+bind` (`0x80036984`): `cam.y = min(cam.y, ground − CAMERA_FLOOR)` (never below eye
  height), then clamp cam.x to [CAM_BIND_XMIN, XMAX] and cam.z to [ZMIN, ZMAX].
* `bind_margin(p)` (`0x80036AA8`) = smallest distance from point p to the four bind walls.
* `back_off(target, R)` (`0x80036BC0`): `R' = min(R, bind_margin(target))`; `d = |cam−target|_xz`;
  if d < R': look at target, then move the camera **backwards along its forward vector by (R'−d)/2**.

### 3.4 Mode rules (positions; "fwd" = current camera forward vector)
* **Modes 0 and 1 – pilot on the ground** (the RC-sim view):
  * If `d_xz(cam, heli) ≤ 400`: `back_off(heli, 400)`, side-step, floor_snap (no bind clamp this frame).
  * Else mode 0 (walk, `0x80037030`): `d = d_xz`;
    if d > 400: `cam.xz += fwd.xz·(d−400)/16`; if d < 200: `cam.xz −= fwd.xz·(200−d)/16`.
    Then side-step, floor_snap, floor_clamp+bind.
  * Else mode 1 (stand): position unchanged; side-step, floor_snap, floor_clamp+bind.
  * Net effect: mode 0 follows the helicopter keeping ≈400 units horizontal distance (easing 1/16 per
    frame when farther, ½ of the deficit per frame when nearer); mode 1 stands still and only steps
    back if the heli comes closer than 400.
* **Mode 2 – loose follow** (`0x80037148`): `d = |cam−heli|` (3-D); if d > 750: `cam += fwd·(d−750)/32`;
  if d < 200: `cam −= fwd·(200−d)/32`. Then side-step, floor_clamp+bind.
* **Mode 3 – close chase** (`0x80036CE8`):
  ```
  chase = heli_pos − CLOSE_CHASE_DIST · heli_body_Z   (x,z from this; y = heli y)
  look at chase; d = |chase − cam|
  if d > 6: cam += fwd · min(d/8, 256)              # 1/8 easing, ≤256 units/frame
  R = min(CLOSE_CHASE_DIST, bind_margin(heli)); rmin = 5R/8
  d2 = |cam − heli|; if d2 < rmin: look at heli; cam −= fwd·(rmin−d2)/2
  ```
  then side-step, floor_clamp+bind.
* **Mode 7 – final**: camera position eases ¼ per frame toward FINAL_CAM_POS; look target eases ¼
  toward FINAL_CAM_TAR.
* **Mode 9 – attract orbit**: angle += 0x2D82D8 (≈45.5 units ≈ 4°/frame);
  `cam = heli + RotY(angle)·(−3500, −900, 0)`; zoom offset reset to −100.

**Side-step / walk (L1/R1, all of modes 0–3)**: `target = −100` while L1 held, `+100` while R1 held,
else 0. `s += (target − s)/k` with k = 2 while a button is held, 8 after release; every frame
`cam += right_vector · s` (up to 100 units/frame sideways, easing in/out).

### 3.5 Look target smoothing (`0x80037824` + `0x8003771C`)
* Mode 1: target = exact helicopter position (no lag).
* All other modes: smoothed target L (reset to the heli when a camera is (re)initialised):
  ```
  e = (heli − L)/4  (per axis)
  per axis: e = sign(e)·max(|e| − dead, 0), dead = 16 units for X/Z, 32 for Y
  L += e
  ```
  i.e. ¼-per-frame lag with a dead-band that ignores small movements (stable framing).
* Mode 7: L eases ¼ toward FINAL_CAM_TAR. Level/script var `CAMLOOK` overrides the target.

### 3.6 Constants summary
Pilot keep-distance 400 (min) / 200..400 (walk band), easing 1/16 and ½; loose follow 200..750,
easing 1/32; chase easing 1/8, max step 256, min distance 5/8·CLOSE_CHASE_DIST; target lag ¼ with
dead-band 16/32; side-step 100 units/frame (ease ½ / ⅛); orbit radius 3500, height 900, 4°/frame;
projection H 512 (slot 5: 1256); floor clamp via CAMERA_FLOOR; bounds via CAM_BIND_*.

---------------------------------------------------------------------------------------------
## 4. Rotor animation and shadow (`0x8005CBDC`, chopper render)
* Rotor spin is **purely cosmetic and time-based, not RPM-based**: with `n` = vblank count (frozen
  while paused), main rotor yaw angle = `−199·n` (≈17.5° per vblank) and tail rotor angle about X =
  `−200·n`. The main rotor head is additionally tilted by the cyclic: rotX(`cP·128`), rotZ(`cR·128`)
  (±11.25°). Rotor model offsets: main rotor Y = MAINROTOR_YOFFSET/8; tail rotor Z = TAILROTOR_ZOFFSET/8,
  Y += TAILROTOR_YOFFSET/8 (per-model variants `_%d`).
* Shadow `MDL_VSHADOW`: drawn with the chopper transform using render type 7 when global
  `0x800C3B90 == 1` (settings flag); projection details not traced.

---------------------------------------------------------------------------------------------
## 5. Crash handling
* **Blade/tail strike** (rotor-rim or tail point below ground, `0x800171F4` → `0x80017214`), skipped in
  game state (5,4):
  1. `0x80016FC0` crash effects: full rumble; if not already dead: camera forced to mode 0 placed at
     the current camera position; state `gp+0x274 = 1` (dead); all controls disabled (C+0x3DC |=
     0xF0000000); death timer started (level var DEATH_TIMER_INIT); crash effect chosen by climb rate:
     ≥ −10 → light, ≥ −20 → medium, otherwise heavy (`0x80016CF8/0x80016D80/0x80016E8C`; no-analog
     case `0x80016C70`); training balls detached.
  2. Bounce: `vel.y = k` where k starts at −30 (upwards) and becomes −25, −20 … 0 with each further
     strike (`gp+0x278 += 5`, capped at 0).
  3. Random tumble: yaw rate and roll rate set to one of four patterns (rand & 3), e.g.
     (−200−r, +200+r), (+200−r, r−200), (−300−r, +250+r), (−250−r, −324+r) angle-units/frame with
     r = rand·16 raw.
* **Object collision crash** (`0x80017110`): same effects; velocity = (heli − obstacle)/30 (pushed away),
  yaw rate −200.
* **After death** (`0x80017338`, real-time ticks): at 150 ticks (3 s) fade/transition starts; at
  200 ticks (4 s) the run ends (`gp+0x274 = 2`, state request 8 → restart/result screen). There is no
  in-place respawn; a time penalty is not applied in the EXE.
* A hard landing (climb rate < −24 with flag 0x10 in game state (5,4)) also triggers the crash path
  (see PHYSICS_RE §9.3).

---------------------------------------------------------------------------------------------
## 6. Uncertainties
1. Actual in-flight frame rate (variable; see §1.1) – needs emulator measurement.
2. Auto-level's "stick centred" test reads the signed values derived from bytes 4/5 (right stick);
   with the default EuropeFlip = 0 the right stick carries throttle/yaw, not cyclic – possibly a bug,
   or the dead-zone helper `0x80041F78` changes the meaning; verify.
3. Sign of the side-step (L1 = left?) depends on the right-vector orientation after the 180° roll.
4. Pause/menu flow on Start and the mission-time/medal comparison live partly in overlays.
5. Mode 8 (`0x80037B64`) and the shadow render type were not analysed.
