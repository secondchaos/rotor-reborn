# R/C Stunt Copter (SLES-02140, PAL-DE) – Flight physics & controls specification

Clean-room behavioural specification derived from static analysis of `SLES_021.40`.
Addresses are RAM addresses (file offset + 0x7F800). This document describes *behaviour*
(state, constants, equations, order), not code.

## 0. Conventions

* **Fixed point**: almost everything is signed 16.16 (`1.0 = 0x10000`). Below, "raw" = the integer
  stored, "real" = raw/65536.
* **Multiply** helper `0x8001D468`: `fx_mul(a,b) = (a*b) >> 16` (64-bit product).
* **Divide** helper `0x8001D488`: `fx_div(a,b) = (a / (b >> 4)) << 12` (integer quotient, so results
  are quantised to 1/16; returns 0 if a==0).
* **Angles**: 4096 = 360°. Angular state values are 16.16 *of angle units* (integer part = 1/4096 turn).
  `sin/cos` (`0x800830CC` / `0x8008319C`) take the integer angle and return 4096-scale; the game
  shifts left by 4 to obtain 16.16.
* **Axes**: PSX convention, **+Y is down**. "Height" means negative Y.
* **Matrices**: 3×3 of 16.16 words, row-major (row stride 0xC). `M·v` maps local→world.
  Matrix product helper `0x8003FE60(A,B,out)` computes `out = B·A`; therefore the rotate helpers
  `rotX(m,a)` (`0x800401F4`), `rotY` (`0x8004022C`), `rotZ` (`0x80040264`) do `m = m · R(a)`
  (rotation in the **body frame**). `Rx(a) = [[1,0,0],[0,c,-s],[0,s,c]]` (`0x8003E718`), angle taken
  as `a >> 16`.
* **Time step**: there is **no dt**. The whole model advances one fixed step per call of the chopper
  update, which the main loop (`0x80011DF0`) calls once per rendered frame. All "per frame" values
  below are per call. (Frame rate: see Uncertainties – most likely 25 Hz on PAL, possibly 50 Hz.)

## 1. Relevant functions

| Address | Role |
|---|---|
| `0x80017F48` | **Per-frame chopper update** (called from main loop `0x80011DF0` with the chopper object) |
| `0x80015234` | Pad read → normalised control inputs (global array `0x800A0028..0x800A0034`) |
| `0x80017754` | stick byte → signed 16.16 `(b-128)/127` |
| `0x800177C8` | `sign(x)·x⁴` cyclic curve |
| `0x8006A168` | throttle "graph" lookup (editable 5-point curve, per flight mode) |
| `0x80017938/40/48`, `0x800179BC` | store pitch / roll / yaw / throttle commands into chopper |
| `0x800156D8` + `0x80018F3C` | engine RPM spool (first-order lag) + rotor RPMs |
| `0x80015754` + `0x80018E7C` | select pitch range by flight mode; compute rotor lift |
| `0x800157C8` | ground effect |
| `0x80015850` | tail vaning (weather-vane) torques |
| `0x80015A7C` | ground contact: skids, rotor/tail strike, friction, landing impact |
| `0x80015958` | ground friction on velocity |
| `0x800443C4` / `0x80044400` | angular integrate + angular drag |
| `0x80044290` | linear integrate + translational drag |
| `0x80044240` | "move value toward 0 by d (d ≥ 10 raw), no overshoot" |
| `0x800427C4..0x800428BC` | **Auto-level** (inside pad/controller handler) |
| `0x80017A98`, `0x800179D8` | heading lock (game state 3) / tilt limiter (game state 2) |
| `0x80014834` | chopper init (positions, drag tables, flags, calls `0x800144EC`) |
| `0x800144EC` | physics-parameter init (struct P) |
| `0x8001437C` | flight-envelope init (MAX_CHOP_HEIGHT, EXTENT_*) |
| `0x8006A564` | builds the default control graphs |

## 2. State layout (chopper object `C`, pointer at `*(0x8009EEC8)`)

Physics parameter sub-struct **P = C + 0x248** (offsets given as C / P).

| C off | P off | Meaning | Default raw → real |
|---|---|---|---|
| 0x124–0x144 | | Orientation matrix M (3×3, 16.16) | – |
| 0x148/14C/150 | | Position X/Y/Z (16.16 world units) | from level `CHOPPER_*_POS` |
| 0x1BC/1C0/1C4 | | **Angular velocity** about body X (pitch), Y (yaw), Z (roll), angle-units/frame (16.16) | 0 |
| 0x1C8/1CC/1D0 | | **Angular acceleration** X/Y/Z (rebuilt every frame) | 0 |
| 0x1D4/1D8/1DC | | Angular drag minimum X/Y/Z | 0xFA00 (0.977), 0x8C (0.00214), 0x96 (0.00229) |
| 0x1E0/1E4/1E8 | | Angular drag quadratic coef X/Y/Z | 0x28A (0.00993), 0x226 (0.00839), 0x28A |
| 0x1EC/1F0/1F4 | | **Linear velocity** X/Y/Z (units/frame) | 0 |
| 0x1F8/1FC/200 | | **Force/acceleration** X/Y/Z (units/frame²) | rebuilt each frame |
| 0x204/208/20C | | Linear drag minimum X/Y/Z | 0x1000 (0.0625), 0xE00 (0.0547), 0x1200 (0.0703) |
| 0x210/214/218 | | Linear drag quadratic coef X/Y/Z | 0xC (0.000183), 0xF0 (0.00366), 0xC |
| 0x220 | | Cyclic pitch command cP ∈ [-1,1] | |
| 0x224 | | Cyclic roll command cR ∈ [-1,1] | |
| 0x228 | | Yaw acceleration command | |
| 0x22C | | Throttle/collective command t ∈ [0,1] | |
| 0x234 | | |velocity| | |
| 0x238 | | horizontal speed | |
| 0x23C | | prevY − Y (climb rate, + = up) | |
| 0x240 | | previous Y | |
| 0x24C | P+0x04 | ENGINE RPM MAX | 0x7FE00000 → 32736.0 |
| 0x250 | P+0x08 | (unused/0) | 0 |
| 0x254 | P+0x0C | ENGINE IDLE (rpm) | 0x1203D333 → 4611.83 |
| 0x258 | P+0x10 | current engine rpm | idle |
| 0x25C | P+0x14 | ENGINE ACCEL LATENCY (lerp factor) | 0x4000 → 0.25 |
| 0x260 | P+0x18 | ENGINE DECEL LATENCY (lerp factor) | 0x8000 → 0.5 |
| 0x264 | P+0x1C | stunt flag for RPM curve (1 if flight mode 2) | |
| 0x268 | P+0x20 | main rotor rpm = engine/9.8 | |
| 0x26C | P+0x24 | tail rotor rpm = engine/1.8 | |
| 0x270–0x27C | P+0x28..0x34 | pitch-HIGH table per flight mode 0..3 | 54.0, 54.0, 113.78, 54.0 (=4.75°, 4.75°, 10°, 4.75°) |
| 0x280–0x28C | P+0x38..0x44 | pitch-LOW table per flight mode 0..3 | 11.38, 0, −113.78, 11.38 (=1°, 0°, −10°, 1°) |
| 0x2A0–0x2A8 | P+0x58..0x60 | menu/misc values | 8.203, 1.094, 3.258 |
| 0x2AC | P+0x64 | **mass** (multiplies gravity) | 0xAF000 → 10.9375 |
| 0x2B0 | P+0x68 | per-frame decrement of global `0x8009EF9C` (flight timer/fuel?) | 0x1777777 → 23.47 |
| 0x2B4 | P+0x6C | ROTOR PITCH HIGH (active; copied from table each frame) | init 0x666666 (9°) |
| 0x2B8 | P+0x70 | ROTOR PITCH LOW (active) | init −0x222222 (−3°) |
| 0x2BC | P+0x74 | rotor "diameter" factor D | 0x98800 → 9.53125 |
| 0x2C0 | P+0x78 | rotor "chord" factor Ch | 0x6400 → 0.390625 |
| 0x2C4 | P+0x7C | (1.8, tail ratio copy?) | 0x1CC00 → 1.797 |
| 0x2C8 | P+0x80 | TAIL VANE – X (pitch vaning) | 0xFA0 → 0.0610 |
| 0x2CC | P+0x84 | TAIL VANE – Y (yaw vaning) | 0x157C → 0.0839 |
| 0x2D0–0x2E8 | P+0x88..0xA0 | menu copies (0x28A, 0x226→0x1388, 0x28A, 0x3C…) | not used by flight code |
| 0x2EC | P+0xA4 | GROUND FRICTION | 0x8000 → 0.5 |
| 0x2F0 | P+0xA8 | ENVIRONMENT – GRAVITY | 0x1B58 → 0.10681 |
| 0x2F4 | P+0xAC | ROTOR WING EFFECT | 0x1388 (0.076) – **not used** by flight code |
| 0x2F8 | P+0xB0 | TAIL SENSITIVITY (plain integer multiplier) | 15 |
| 0x2FC.. | P+0xB4.. | envelope struct E (see §9) | |
| 0x308/30C/310/314 | | channel enables: throttle / yaw / pitch / roll (0 = channel forced to 0) | 1 |
| 0x318 | | ceiling Y (MAX_CHOP_HEIGHT) | −1500.0 |
| 0x31C/320/324/328 | | X max / X min / Z max / Z min | +5000/−5000/+5000/−5000 |
| 0x32C | | training "stick/balls" attachment active (STICK_ENABLE) | |
| 0x334–0x360 | | 4 skid contact points, world (FL, FR, BL, BR) | |
| 0x364–0x390 | | same points, previous frame | |
| 0x394–0x3C0 | | |per-frame movement| of each skid point | |
| 0x3C8 | | **flight mode**: 1 = normal, 2 = stunt (0 transient) | STUNT_ON → 2 |
| 0x3CC | | **auto-level on** | 1, or level var AUTO_ON |
| 0x3DC | | control-disable bits: 0x40000000 pitch, 0x80000000 roll, 0x10000000 yaw, 0x20000000 throttle fixed at stick centre; 0x40 = crashed/hidden etc. | |

Globals: `0x8009EF28` (= gp+0x258) "**COLLECTIVE CLIP**" = hover-softening threshold T,
default 0xF800 (0.969); 0x1A800 (1.656) in game state (3,0). Control inputs:
`0x800A0028` pitch, `0x800A002C` roll, `0x800A0030` yaw, `0x800A0034` throttle.

## 3. Controller mapping (`0x80015234`)

Analog pad bytes (libpad buffer, entries of 0x1C bytes at `0x800B9DB8`, active pad index
`0x8009EF90`): byte4 = RX, byte5 = RY, byte6 = LX, byte7 = LY (0..255, 128 centre, 0 = up/left).

Helpers:
* `lin(b) = (b − 128)/127` (16.16, ≈ −1.008..+1.0)
* `cyc(b) = sign(lin(b)) · lin(b)⁴` (very soft centre)
* `thr_graph(b, mode)` = editable 5-point piecewise-linear curve sampled at b (64 bytes per
  segment), output clamped to [0,1]. Default points (b = 0,64,128,192,255) → 1.0, 0.75, 0.5, 0.25, 0.0,
  i.e. `t ≈ (255 − b)/255` (stick up = full). Graphs exist per flight mode (0..3), all default linear.

Two layouts selected by global `0x800C3B88`:

| Channel | `0x800C3B88 == 1` (throttle on left stick, "RC Mode 2") | otherwise (throttle on right stick, "RC Mode 1") |
|---|---|---|
| Yaw (tail) | `lin(LX)` | `lin(RX)` |
| Cyclic pitch | `cyc(RY)` | `cyc(LY)` |
| Cyclic roll | `cyc(RX)` | `cyc(LX)` |
| Throttle/collective | `thr_graph(LY, mode)` | `(256 − RY)·65536/255` (linear, no graph) |

(The cyclic channels also call a per-mode "cyclic graph" lookup, default V-shape 0.7/0.4/0/0.4/0.7,
but the result is discarded in this build – the effective curve is `sign·x⁴`.)

Then channel-enable flags in E (C+0x308..0x314) zero channels; if controls are globally disabled
(`gp+0x2BC != 1`, e.g. cut-scenes) all four are 0. In the update, flag bits in C+0x3DC skip the
store of individual commands (they keep last value); bit 0x20000000 forces throttle = `thr_graph(128)`.

**Stunt toggle**: when level var `STUNT_ENABLE == 1`, a pad button (bit 0x01000000 of the game's
button word) toggles flight mode 1 ↔ 2 (debounce via `0x8004414C`). Any mode other than 1/2 is
forced to 1 at end of frame.

**Digital pad**: the game recommends a Dual Analog; a digital pad is detected (type 0x41) for menus/
auto-level; flight code only reads the analog bytes (see Uncertainties).

## 4. Per-frame update order (`0x80017F48`)

1. Save old position. Decrement global timer `0x8009EF9C` by P+0x68.
2. Read pad → inputs (§3).
3. Store commands (unless disabled by C+0x3DC bits):
   * `cP = in_pitch` → C+0x220; `cR = in_roll` → C+0x224
   * yaw: `C+0x228 = C+0x1CC = TAIL_SENS · y³` where y = yaw input (TAIL_SENS = 15 → max 15.0 angle-units/frame²)
   * throttle: `t = min(in_throttle, 1.0)` → C+0x22C
4. If game state 3: heading lock (`0x80017A98`, §10).
5. **Engine** (§5): stunt flag, RPM lag, rotor RPMs.
6. **Lift** (§6) `L`. Store `L` (global `0x8009FAD0`).
7. Force vector: `F = M · (0, −L, 0)` (thrust along body −Y, i.e. body "up").
8. **Cyclic angular accelerations** (§7).
9. `C+0x1F8..0x200 = F`. Ground effect adjusts F.y (§8).
10. **Gravity + hover softening**: `W = fx_mul(GRAVITY, MASS)` (= 1.1683). `N = W + F.y`.
    If `|N| < T` (COLLECTIVE CLIP, 0.969): `N = N · sin(90° · |N| / T)`
    (game state (3,0): `N = N · sin(90° · (1 − cos(90°·|N|/T)))`). `F.y = N`.
    → net vertical force is quadratically softened near equilibrium, making hover easy.
11. **Position** `pos += vel` (uses velocity from the previous frame).
12. **Tail vaning** (§7.3) adds to angular accelerations.
13. Level locks: `CHOPPER_LOCK_X_ROT` → ωx = αx = 0; `LOCK_Y_ROT` → ωy = αy = 0 then heading lock;
    `LOCK_Z_ROT` → ωz = αz = 0; `CHOPPER_LOCK_XZ` → vel.x = vel.z = 0 and X/Z restored;
    `CHOPPER_LOCK_Y` → vel.y = F.y = 0 and Y restored.
14. **Ground contact** (§9).
15. **Angular integration**: `ω += α`; then per axis `d = max(min_i, k_i·ω_i²)`, `ω_i` moved toward 0
    by `max(d,10 raw)` without crossing zero.
16. **Orientation**: `M = M · Rx(ωx) · Ry(ωy) · Rz(ωz)`, then re-orthonormalise (`0x8003F49C`).
17. **Linear integration**: `vel += F`; then per axis `d = max(min_i, k_i·v_i²)`, `v_i` moved toward 0 by d (≥10 raw).
18. Bookkeeping: |vel|, horizontal speed, climb rate C+0x23C = prevY − Y.
19. Envelope clamps (§9.4). Effects, mission checks, stunt toggle.

Note: position uses the *old* velocity (step 11) and velocity is updated at step 17; reproduce this
order for identical feel.

## 5. Engine / rotor RPM (`0x800156D8`, `0x80018F3C`)

```
stunt = (flight_mode == 2)
t' = stunt ? 2·|t − 0.5| : t          # idle-up: in stunt, both stick ends = full rpm
target = (RPM_MAX − IDLE) · t' + IDLE   # 4611.8 … 32736
k = (target − rpm > 0) ? ACCEL(0.25) : DECEL(0.5)
rpm += (target − rpm) · k              # first-order lag, per frame
rotor_rpm = rpm / 9.8   (fx_div, quantised 1/16)   # main rotor (max ≈ 3341)
tail_rpm  = rpm / 1.8                               # (visual/sound)
```
Time constants: spool-up ≈ 1/0.25 → ~4 frames (63 %), spool-down ~2 frames.

## 6. Rotor lift (`0x80015754` → `0x80018E7C`)

```
hi = PITCH_HIGH_TABLE[mode], lo = PITCH_LOW_TABLE[mode]      # copied to P+0x6C / P+0x70
pitch = (hi − lo) · t + lo           (angle units, integer part used)
r = trunc(rotor_rpm / 64) / 8        (≈ rotor_rpm / 512; 6.53 at max rpm)
L = sin(pitch) · D · Ch · cos(pitch) · r
```
with D = 9.53125, Ch = 0.390625 (sin/cos 12-bit precision, ×16). (A `π·D²` term is computed and
discarded.) Uses raw `t`, not the stunt-folded t'.

* Normal mode (pitch 0°…4.75°): `L_max ≈ 0.0825·3.723·6.53 ≈ 2.0` vs weight 1.168 → hover ≈ 58 % stick at full rpm.
* Stunt (−10°…+10°): `L ∈ [−4.1, +4.1]`, zero at mid-stick (negative lift = inverted flight possible).
* Lift is linear in rotor rpm, so throttle response has the rpm lag of §5.

## 7. Rotational dynamics

### 7.1 Cyclic (steps 8)
```
Tq = −1000·L − 0.5                      (16.16 → real; Tq ≤ 0 normally)
normal mode:  Tq = min(Tq, −1000)       # always at least 1000 authority
stunt mode:   Tq = clamp(2·Tq, −3000, +3000); if t < 0.5: Tq = −Tq
R  = I · Rx(4·cP) · Rz(4·cR)            # cP,cR ∈ [−1,1] → ±4 angle units (≈0.35°)
v  = R · (0, Tq, 0)
α_pitch (C+0x1C8) = −v.z
α_roll  (C+0x1D0) =  v.x
```
Effectively `α ≈ |Tq| · sin(4·c · 2π/4096)` ≈ `|Tq|·0.00614·c`: cyclic authority scales with lift
(min 1000 → ≈6.1 units/frame², L=2 → 2000 → ≈12.3). In stunt mode, when collective is below centre
(negative pitch) the cyclic response is mirrored so that controls stay "pilot-relative" to thrust.
These accelerations are *rebuilt every frame* (no memory); the angular velocity (with drag) carries
the motion. Equilibrium rates: pitch `ω = sqrt(α/0.00993)`, e.g. α=6.1 → ω≈24.8 units/frame
(≈2.2°/frame).

### 7.2 Yaw
`α_yaw = 15 · y³`, y ∈ [−1,1] (C+0x1CC). With drag k=0.00839: max yaw rate ≈ 42 units/frame
(≈3.7°/frame). No torque reaction from the main rotor.

### 7.3 Tail vaning (`0x80015850`)
```
s = |vel|; u = vel / s
xb = (M00, M10, M20) (body X axis), yb = (M01, M11, M21) (body Y axis)
α_yaw   += (u·xb) · s · VANE_Y (0.0839)
α_pitch −= (u·yb) · s · VANE_X (0.0610)
```
→ sideways motion yaws the nose into the wind; vertical motion through the disk pitches the nose.

### 7.4 Angular drag
Per axis (`0x80044400`): `d = max(MIN_i, K_i·ω_i²)`, `d = max(d, 10/65536)`, ω_i → 0 by d.
Defaults: K = (0.00993, 0.00839, 0.00993), MIN = (0.977, 0.00214, 0.00229) [X has a large
Coulomb term].

### 7.5 Auto-level (`0x800427C4`, runs in the controller handler once per pad poll)
When `C+0x3CC == 1` (AUTO_ON) for the active pad, and the cyclic stick is centred (deadzoned
analog bytes zero; for a digital pad: no d-pad bit):
```
M01 -= M01/8;  M10 -= M10/8;  M12 -= M12/8;  M21 -= M21/8
```
(the terms coupling body-Y with world-Y; decays tilt by 1/8 per poll, orthonormalised later).
Additionally, if auto-level is on **and** not stunt mode: `if M11 < 0.742 (0xBE00): M11 = 0.742` –
a hard tilt limit of ≈ 42°. In stunt mode or with AUTO off neither applies.
HUD icons `FRM_AUTO_LEVEL` / `FRM_STUNT` show the state.

## 8. Ground effect (`0x800157C8`)
```
h = |Y − ground_height(X,Z)|          (0x800454A0)
g = fx_div(100.0, 4h)  = floor(400/h)/16
F.y −= (g²)/64                       (upward)
```
Zero for h > 400; tiny otherwise (h=50 → 0.0039). Practically negligible but reproduce for fidelity.

## 9. Ground contact (`0x80015A7C`)

### 9.1 Contact points
From level vars (integers): skids `SKIDC_LEFTRIGHT`, `SKIDC_HEIGHT`, `SKIDC_FRONT`, `SKIDC_BACK`;
local points (±LR, HEIGHT, −FRONT) and (±LR, HEIGHT, −BACK) – order FL(+LR,front), FR(−LR,front),
BL(+LR,back), BR(−LR,back). If STICK/training balls active (C+0x32C) the `BALLC_*` set replaces
them. In game state (3, sub<3) fixed points (±20, 20, ±20). Rotor rim: `ROTC_XOFFSET±ROTC_RADIUS`,
`ROTC_YOFFSET`, `ROTC_ZOFFSET±ROTC_RADIUS` (4 points); tail: `TAILC_X/Y/ZOFFSET`.
All transformed by M and translated by position. Ground = `ground_height(x,z)` per point.

### 9.2 Skid response (per skid i, opposite = diagonal skid j)
If the skid is below ground (`p_i.y > ground_i`):
```
dv  = |p_i − p_i_prev|  (component-wise abs)
s   = |ground_i − ground_j| >> 3      (>> 8 in game state (3,5))
FL: ωz −= s + dv.y; ωx −= s + dv.y
FR: ωz += s + dv.y; ωx −= s + dv.y
BL: ωz −= s + dv.y; ωx += s + dv.y
BR: ωz += s + dv.y; ωx += s + dv.y
friction (0x80015958): f = vel.y · FRICTION(0.5);
    if f ≥ 0: vel.x, vel.z each moved toward 0 by f; vel.y = f
rumble with intensity from dv
```
(i.e. touching skids rotate the craft to sit flat on the slope, damp bounce by ½ and apply
Coulomb-style friction proportional to downward speed, applied once per touching skid.)
If the skid is **not** touching: tipping acceleration `±0.114 (0x1D20)` to αx/αz:
FL: αz+=, αx+=; FR: αz−=, αx+=; BL: αz+=, αx−=; BR: αz−=, αx−=. (Cancels when all four are
airborne; when some touch, the craft tips toward the unsupported side.)

### 9.3 Landing impact & penetration
* Impact sounds when any skid touches (rate-limited): climb rate C+0x23C < −24 → hard (0xD6, and in
  game state (5,4) with flag 0x10 → crash/explosion), < −15 → medium, < −10 → light.
* Skids with |ground_i − p_i.y| ≤ 3.99 set "on ground" bits (C+0x3E0; C+0x3DC bit 4 = landed).
  Two adjacent/diagonal patterns (bits 6 or 9) mark "level on ground" (C+0x3E8).
* Penetration: `depth = max_i(p_i.y − ground_i, 0)`; `Y −= depth`; if `vel.y > 0` → `vel.y = 0`.
* Rotor-rim or tail point below ground → blade strike/crash handler `0x800171F4` (unless in
  invulnerable state `0x80014148`).

### 9.4 Envelope (after integration)
* Ceiling: `if Y < MAX_CHOP_HEIGHT: Y += (MAX − Y)/8; if vel.y < 0: vel.y = 0` (soft push, default −1500).
* Walls: `X > XMAX → X −= (X−XMAX)/16`; `X < XMIN → X += (XMIN−X)/16`; same for Z (soft, no velocity change).
  Level vars `EXTENT_XMIN/XMAX/ZMIN/ZMAX` and `MAX_CHOP_HEIGHT` override defaults (integers, ×65536).
  Alternative presets for game modes 2/3: `0x80014154` / `0x80014264` (e.g. ceiling 400, X ±500, Z 900…1700).

## 10. Special modes
* **Heading lock** (`0x80017A98`, game state 3 or CHOPPER_LOCK_Y_ROT): normalises body X axis and adds
  `2·xb.z` to ωy, holding the nose direction.
* **Tilt limiter** (`0x800179D8`, game state (·,2)): if |M10|/|M12| exceed 0.586 (300/512) the
  excess is subtracted from ωz / added to ωx.
* **Initial values** (`0x80014834`): flight mode 0→ STUNT_ON==1 gives 2; AUTO default 1 (level var
  AUTO_ON overrides); if level has no FLIGHT_SETTINGS both are 0 (mode becomes 1 next frame).
  Spawn Y on terrain type 1: ground height − 40.

## 11. Level variables used by flight code
`CHOPPER_X/Y/Z_POS`, `TERRAIN_TYPE`, `MAINROTOR_YOFFSET`, `TAILROTOR_ZOFFSET` (÷8), `AUTO_ON`,
`STUNT_ON`, `STUNT_ENABLE`, `FLIGHT_SETTINGS`, `STICK_ENABLE`, `CHOPPER_LOCK_X_ROT/Y_ROT/Z_ROT`,
`CHOPPER_LOCK_XZ`, `CHOPPER_LOCK_Y`, `MAX_CHOP_HEIGHT`, `EXTENT_*`, `SKIDC_*`, `BALLC_*`,
`ROTC_*`, `TAILC_*`, `SKID_Y`, `CHOP_SMOKE_FLAG`.
`CHOPPER_NO_CYCLIC`, `AUTO_ENABLE`, `PHYSICS_SET` do **not** appear as strings in the executable –
probably unused by this build (or matched by another mechanism).

## 12. Debug-tunable names → fields
COLLECTIVE CLIP → T (`0x8009EF28`); ENVIRONMENT-GRAVITY → P+0xA8; GROUND FRICTION → P+0xA4;
TAIL VANE X/Y → P+0x80/0x84; TAIL SENSITIVITY → P+0xB0; ROTOR PITCH HIGH/LOW → P+0x6C/0x70 (but
overwritten each frame from the per-mode tables); ROTOR WING EFFECT → P+0xAC (unused); ENGINE IDLE
→ P+0xC; ENGINE RPM MAX → P+4; ENGINE ACCEL/DECEL LATENCY → P+0x14/0x18; DRAG Rot X / RotMIN X /
Rot Y / Rot Z → C+0x1E0/0x1D4/0x1E4/0x1E8; DRAG Tran MinY / X / Y / Z → C+0x208/0x210/0x214/0x218.
The "chopper modification" menu (`0x8006B110`) only draws labels (Maximum/Minimum RPM, ratios
9.8/1.8, pitch angles, diameter, chord, coef of lift, ground effect, vaning X/Z, drags); slider-to-
field mapping not traced.

## 13. Uncertainties / TODO
1. **Frame rate**: no dt; physics is per rendered frame. The frame end does `VSync(0)` after the
   draw/swap; the actual rate (25 vs 50 Hz) depends on render load and was not confirmed. All rates
   above are per frame; if reimplementing at 50 Hz for a 25 Hz original, halve per-frame constants
   appropriately (or simply run the model at the original rate with interpolation).
2. Sign conventions of Rz and of the vane terms were inferred from the matrix layout; verify
   visually (push right stick right → roll right).
3. Which pad button is bit 0x01000000 (stunt toggle), and the default of `0x800C3B88` (layout).
4. Digital-pad flight emulation not found in the flight path; the auto-level checks the d-pad for
   digital pads, so some mapping into the analog bytes may exist elsewhere.
5. `0x8003F49C` assumed to be orthonormalisation; `0x80044240`'s minimum step of 10 raw applies to
   both drag functions.
6. Global `0x8009EF9C` decremented by 23.47/frame – likely a flight-time/fuel counter, not traced.
7. Cyclic-graph lookups (`0x8006A224/0x8006A2EC`) are executed but their results discarded – may be a
   bug in the shipped game; faithful behaviour is `sign·x⁴`.
8. Auto-level runs in the pad handler; assumed once per frame.

## 14. Follow-up findings (see also CAMERA_AND_INPUT.md)
* **Tick rate**: physics runs once per rendered frame; a frame ends with "wait for GPU" + `VSync(0)`,
  with no limiter or dt. The rate therefore varies (50/25/16.7 Hz) with render load. 25 Hz is the
  recommended fixed tick for a port; confirm in an emulator. Real-time clocks (mission time, death
  timer) count PAL vblanks (50 per second) independently of this.
* `0x8009EF9C` (gp+0x2CC), decremented by P+0x68 every frame, is never read (dead feature).
* **Stunt toggle button = L2** (press edge, game bit 0x0100). Shoot = R2 (or ✕ on an analog pad).
  Camera cycle = Select. L1/R1 = camera side-step.
* **`0x800C3B88` = "EuropeFlip" setting, default 0** → throttle on right stick Y (linear), yaw on
  right X, cyclic on the left stick. 1 = throttle on left Y (curve). Set only by the options overlay.
* Digital pads: there is no flight mapping (analog required in practice).
* Auto-level's "stick released" test looks at the right stick's centred values (bytes 4/5) – see
  CAMERA_INPUT_RE §6.
* Rotor visuals are time-based (−199·vblank angle units), not linked to rotor RPM.
* Blade strike: chopper bounces up (vel.y = −30, then −25, −20 … on later strikes) with a random
  ±200..324 yaw/roll tumble, controls cut, camera switches to ground pilot. The run ends 4 s
  (200 vblanks) later.
