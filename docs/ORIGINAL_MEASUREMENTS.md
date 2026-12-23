# Measurements from the running original (SLES-02140) – physics validation

These numbers come from watching the original game run in an emulator. No game code was copied;
we only read and wrote RAM. Compare them with `PHYSICS.md`.

## Method

* **Emulator:** PCSX-Redux AppImage (dev build b9df8e0d, from distrib.app) using its built-in
  **OpenBIOS**, so no Sony BIOS was involved. Command line:
  `-no-ui -safe -testmode -debugger -interpreter -iso <cue> -run -dofile=exp.lua`.
  Breakpoints only fire with the interpreter, not the dynarec.
* **Scene:** the attract demo. It starts about 120 s after boot (≈6000 vblanks) and puts the chopper at
  X=−370, Z=2028; the ground there is at Y≈734.2. Every experiment resets the chopper state itself
  (position, velocity, angular velocity, identity matrix, RPM preset to its target), so the demo's own
  flight path doesn't matter.
* **Hooks:** two Lua exec breakpoints:
  * `0x80017FA0` (the `jal` to the pad reader) writes the analog bytes into the active pad entry,
    `0x800B9DB8 + 0x1C·[gp+0x2C0]`.
  * `0x80017FA8` (right after the pad read) logs the state, forces flight mode 1 (normal) and also
    writes the input globals `0x800A0028..34`.
* **Raw-byte injection works.** On 1794 of 1886 frames, the globals produced by the game's own pad
  routine matched our expected `lin`/`cyc` values exactly. The mismatches are expected: the first frame
  of each phase, and one phase cut short when the demo looped. So all stick-curve findings below come
  from the real pad code.
* **Logging:** one CSV row per physics frame, recorded before that frame's command store. The `cmd*`
  columns therefore show the previous frame's command, and α/ω are the values after the previous
  update.
* **Raw data** (scratchpad, not in the project):
  `/tmp/claude-1000/-home-fragile-Coding-RCStuntCopter/60b2711a-6d02-4082-979c-95d4a34fc46f/scratchpad/emu/run1/log.csv`
  and `.../emu/run2/log.csv`, plus a `summary.txt` in each run directory. The driver script is
  `.../emu/lua/exp.lua`.
* **Parameters read back** from the chopper match `PHYSICS.md`: idle 4611.82, max 32736,
  accel 0.25, decel 0.5, mass 10.9375, gravity 0.10681, collective clip 0.9688, tail sensitivity 15,
  ang. drag min (64000, 140, 150) raw, ang. drag k (650, 550, 650) raw, layout `0x800C3B88` = 0.

## (a) Frame rate

During flight the chopper update `0x80017F48` ran exactly **once every 2 vblanks** in all 3,700
frames logged across both runs. That is **25 Hz on PAL**. The demo itself, with no hooks, also showed
12.5 calls per 25 vblanks.

## Stick mapping (default, `0x800C3B88 = 0`)

Confirmed through the real pad code:

| Stick | Channel |
|---|---|
| Left Y | cyclic pitch |
| Left X | cyclic roll |
| Right X | yaw, `lin`, then `15·y³` |
| Right Y | throttle `(256−b)/255` (up = full) |

* Stick forward (LY = 0) gives cmd −1.0319 and ωx < 0, and the chopper accelerates toward **+Z**.
* Right roll (LX = 255) gives cmd +1.0, ωz > 0, M10 > 0, and the chopper accelerates toward **+X**.
* Yaw right (RX = 255) gives ωy > 0.

## Measured stick and rate values

### Cyclic curve: confirmed as `sign·x⁴`

| Byte | cmd |
|---|---|
| 112 | −0.0003 |
| 96 | −0.0040 |
| 80 | −0.0204 |
| 64 | −0.0645 |
| 48 | −0.1575 |
| 32 | −0.3265 |
| 16 | −0.6049 |
| 0 | −1.0319 |

The roll side is the mirror image, up to +1.0000 at byte 255.

### ⚠ Major discrepancy: cyclic angular acceleration is quantised and biased

α = |Tq| · sinTable(**floor(4·c)**) / 4096, using the 12-bit sine table. The angle is truncated to
an integer with an arithmetic shift, i.e. it rounds toward −∞. At L = 1.1664 (hover):

| cmd c | floor(4c) | α measured | `\|Tq\|`·sin12/4096 |
|---|---|---|---|
| −0.0003 … −0.1575 (bytes 48–112) | −1 | −1.7093 | 1166.4·6/4096 = 1.709 |
| −0.3265 | −2 | −3.7035 | ·13/4096 = 3.702 |
| −0.6049 | −3 | −5.4128 | ·19/4096 = 5.411 |
| −1.0319 | −5 | −8.8314 | ·31/4096 = 8.83 |
| +0.0003 … +0.1575 | 0 | **0** | 0 |
| +0.3265 | 1 | +1.7093 | |
| +0.6049 | 2 | +3.7035 | |
| +1.0 | 4 | +7.1221 | ·25/4096 = 7.12 |

What this means:

* Each side has only about 5 discrete authority levels.
* **Forward and left** stick get one extra level compared with back and right, and even the smallest
  deflection gives level −1.
* Full forward is 8.83 versus full back/right at 7.12.

`PHYSICS.md` §7.1 predicted a smooth `|Tq|·0.00614·c`. That is wrong in the low and mid range and for
the sign asymmetry.

### Run 1 check, at L = 1.323

* Full forward: α = −10.017, matching 1323.5·31/4096.
* Half stick (byte 64): α = −1.9388, matching 1323.5·6/4096. Under the old formula this would have been
  only 0.52.

### Authority vs lift

| Throttle | L | α at full forward | α/(31/4096) = effective `\|Tq\|` |
|---|---|---|---|
| 0.6 | 0.78 | −7.872 | 1040 |
| 0.75 | 1.166 | −8.831 | 1167 |
| 0.80 | 1.323 | −10.017 | 1324 |
| 1.0 | 2.003 | −14.359 | 1897 |

These roughly follow `max(1000, 1000·L)`. The 1040 and 1897 entries are slightly off; this was not
investigated. Possibly L that frame differed from the logged value of the previous frame.

### Angular drag: large Coulomb term on pitch confirmed

* **Holding half stick** (α = 1.9388), ωx grows by exactly **0.9622 per frame**, which is
  1.9388 − 0.977 (DRAG RotMIN X).
* **After release**, ωx decays quadratically at first (−21.75 → −17.03 → −14.13), then
  **linearly by about 1.02 per frame** (0.977 plus a small vane term) until it reaches exactly 0.
  It stops within about 14 frames after a full-stick pitch.
* **Roll has no Coulomb term:** after release ωz decays only quadratically and is still 3.6 after
  20 frames.
* **Equilibrium rates:**
  * pitch 21.75 at α = 10.02
  * roll 20.45 at α = 8.08 (L = 1.32)
  * yaw 27.28 at α = 15
  * These match `(ω+α)²·k = α`, i.e. the logged ω is after drag. The "≈42" figure in `PHYSICS.md`
    §7.2 is ω+α *before* drag.

### Yaw

cmd and αy = 15·lin³ are confirmed: 0.2399, 1.9196, 6.4785 and 15.0 for bytes 160, 192, 224 and 255.

* **Full right, 10 frames:** ωy goes 13.11, 21.48, 25.31, 26.67, 27.10 … 27.28. After release it
  decays 21.03, 17.32, 14.80 … 2.93 at 35 frames, quadratically with a tiny minimum.
* **Heading change:** about 37° after the 10-frame burst (M02 = 0.537), and about 53° by 35 frames
  after release (M02 = 0.803).

### Roll (full right, 10 frames, auto off)

* ωz goes 7.43, 13.12, 16.74, 18.71, 19.67 … 20.45.
* The bank angle reaches M10 = 0.349 at release and keeps increasing (0.557 after 20 more frames)
  because roll drag is weak.
* vx builds to 13.4 by 21 frames after release.

## Auto-level

* **It acts while the cyclic (left) stick is held.** With full forward held for 15 frames, M12
  reached 0.289 with auto on versus 0.622 with auto off. This confirms that the "stick released" test
  looks at the right stick.
* **Decay:** after release the tilt terms shrink by a factor of **0.875 (= 7/8) per physics frame**
  (M12: 0.0983 → 0.0859 → 0.0750 → 0.0656), i.e. once per frame.
* **Tilt limit:** with auto off and full forward, M11 fell to 0.671 (≈48°) and stayed there, so
  there is no limit when auto is off. With auto on, M11 never went below 0.944.
* **With auto off, the attitude holds** once ω reaches 0 (Coulomb drag stops it), and the chopper
  keeps accelerating: vz rises by 0.339 per frame at 18° tilt. That equals L·sin − 0.0703
  (the linear drag minimum on Z).

## Throttle, hover, take-off

### Steady state per throttle setting, in mode 1

| t | rpm | L | vel.y after 40 frames (+ = down) |
|---|---|---|---|
| 0.30 | 13049 | 0.239 | +14.74 |
| 0.40 | 15861 | 0.379 | +13.24 |
| 0.50 | 18674 | 0.575 | +10.31 |
| 0.60 | 21487 | 0.781 | +5.96 |
| 0.65 | 22892 | 0.911 | +1.92 |
| **0.70** | 24299 | 1.019 | **0.000** |
| **0.75** | 25705 | 1.166 | **0.000** |
| **0.80** | 27111 | 1.323 | **0.000** |
| 0.85 | 28518 | 1.458 | −2.99 |
| 0.90 | 29923 | 1.627 | −7.66 |
| 1.00 | 32736 | 2.003 | −14.11 (terminal) |

### ⚠ Discrepancy: hover is a wide dead band, not a point

* Hover softening N·sin(90°·|N|/T) combined with the linear drag minimum on Y (0.0547) means the
  velocity stays **exactly 0** for |N| ≲ 0.18. That is L ∈ [~0.99, ~1.35], or **t ≈ 0.69 … 0.81**
  (right-stick byte ≈ 50 … 80).
* `PHYSICS.md` §6 predicted hover at about 58 % stick. That estimate assumed full RPM. In reality
  target RPM scales with t, so L = W only at t ≈ 0.75.
* In the no-auto run, the chopper tilted 18° stays at constant height because L·cos is still inside
  the band.

### Take-off from the ground (t = 0 → 1)

The chopper rests at Y = 734.24.

| Frame | rpm | L | Y | vel.y |
|---|---|---|---|---|
| 1 | 11726 | 0.72 | | |
| 2 | 16978 | 1.04 | | |
| 4 | | 1.46 | 734.24 | −0.08 (lift-off) |
| 12 | | | 721.9 | −4.19 |
| 25 (1 s) | | | 621.5 | −10.95 |
| 50 (2 s) | | | 297.7 | −13.92 |
| 75 (3 s) | | | −53.5 | −14.10 |

* Terminal climb speed is −14.11 per frame (≈353 units/s). The simple model `(v+F)²·k_y = F` with
  F = 0.835 gives 14.27, so the result is 1 % lower than predicted.
* Free-fall terminal speed at t = 0 is about +14.7 per frame.

### (h) Engine RPM steps

* **0.5 → 1.0:** rpm 18674 → 22189 → 24826 → 26804 → 28287 … This is exactly 0.25·(target − rpm).
* **1.0 → 0:** rpm 32725 → 18669 → 11640 → 8126 → 6369 → 5490 … This is exactly 0.5 decay toward 4611.8.
* **Lift follows immediately:** it changes in the first frame because blade pitch follows t without
  lag; it is then scaled by the lagging rpm.

## Summary of discrepancies vs PHYSICS.md

1. **Frame rate is 25 Hz** (confirmed, constant during flight).
2. **Cyclic α uses floor(4·c) integer angles and the 12-bit sine table.** The result is a staircase
   with 5 levels and a negative-side bias: any forward or left deflection gives at least level −1.
   Full forward is 8.83 and full back/right is 7.12 at hover.
3. Effective torque roughly follows max(1000, 1000·L), with small unexplained deviations at L = 0.78
   and L = 2.0.
4. The hover estimate in `PHYSICS.md` is wrong: it should be about **t ≈ 0.75**, with a dead band of
   t 0.69–0.81 and zero vertical velocity inside it.
5. The quoted "max yaw rate 42" is ω before drag. The logged steady state is 27.3; pitch is 21.7 and
   roll 20.4 at hover lift.
6. Auto-level: 7/8 per frame, and it runs while the left (cyclic) stick is held. Both are confirmed.
7. Everything else matches: RPM lag, lift max 2.003, the x⁴ curve, the yaw 15·y³ law and the
   RotMIN X = 0.977 Coulomb drag.
