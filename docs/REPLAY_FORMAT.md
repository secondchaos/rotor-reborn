# R/C Stunt Copter (SLES-02140) – Demo replay ("VCR REPLAY") format

This is a behavioural description, worked out from the EXE's data flow and checked in the emulator.
No game code was copied.

## 1. Where it lives

* There is only one replay in the game data. It is in `DATA\LEVEL3C.WAD`, a WAD record of type
  **9876 (0x2694)** named `"VCR REPLAY"`, at file offset 0x120. The record length is 23044, and the
  body is **0x59C0 = 22976 bytes**, starting at record+0x48. No other WAD has a type-9876 record.
* `LEVEL3C.WAD` is a common WAD. It loads with every level, together with `FONT.WAD` and
  `GENERALG.WAD`. The WAD record dispatcher (`0x8004D1B8`) copies the body as one fixed 0x59C0-byte
  block into the replay buffer (pointer `gp+0xF60`). It also resets the cursor.
* Replay state (gp = 0x8009ECD0):

  | Address | Meaning |
  |---|---|
  | `gp+0x6AC` | mode: 1 = idle, 2 = recording, 3 = playing |
  | `gp+0x6B0` | byte cursor into the buffer |
  | `gp+0xF60` / `gp+0xF64` | buffer pointer |

  Recording is a developer feature. It writes the buffer to a file named after the level number,
  using the "RECORD" on-screen text. The shipped game only plays back.

## 2. Body layout

| Offset | Size | Content |
|---|---|---|
| 0x000 | 4 | u32 = 0x560, the size of the chopper struct (checked on load, "CHOP STRUCT WRONG SIZE") |
| 0x004 | 0x560 | **Snapshot of the whole chopper object** ("CHOPPER_DATA") at the start of the recording |
| 0x560 | 8 × 2697 | input records, up to 0x59A7 |
| 0x59A8 | 0x18 | unused (zero) |

The first input record starts at 0x560, not 0x564, so it overwrites the last 4 snapshot bytes
(chopper +0x55C..0x55F). This is a quirk of the recorder.

When playback starts, the whole snapshot is copied over the live chopper. Only three live words are
kept: chopper +0x120, +0x154 and +0x188, which look like pointers or handles. The snapshot holds the
start position X = −370.0, Y = 719.2, Z = 2028.0 (16.16 at +0x148/14C/150), plus the orientation,
velocities, RPM and flight mode. So a reimplementation needs the start state as well as the inputs.
The simplest approach is to spawn at that pose with zero velocity and the matching RPM.

### Input record (8 bytes)

| Byte | Content |
|---|---|
| 0..3 | u32 game button word of the active pad (low 16 = held, high 16 = newly pressed; see CAMERA_AND_INPUT.md §2.1). **It is recorded but not restored on playback.** |
| 4 | analog RX (0..255, 128 = centre) |
| 5 | analog RY |
| 6 | analog LX |
| 7 | analog LY |

On playback, only bytes 4..7 are written into the active pad entry (`0x800B9DB8 + 0x1C·[0x800C3B78]`).
The normal flight code then turns them into commands, with default layout `0x800C3B88 = 0`:

* pitch = `cyc(LY)`
* roll = `cyc(LX)`
* yaw = `lin(RX)`
* throttle = `(256 − RY)/255`, clamped to [0, 1]

Here `lin(b) = (b−128)/127` and `cyc = sign·lin⁴` (see PHYSICS.md §3). Buttons have no effect, so the
demo never toggles stunt mode or fires. In the recorded data the button word only holds d-pad bits
(Up/Down/Left/Right, 0x1/2/4/8), which appear to be synthesised from the sticks.

## 3. Rate and timing

* The per-pad input routine (`0x8003E04C`) runs once for each of the two pad ports per game tick. Each
  call advances the replay cursor by one record. **One 25 Hz physics tick therefore uses two records.**
  The recorder wrote the active pad's state on both calls, so records come in identical pairs:
  (1,2), (3,4) and so on. Record 0 stands alone.
* Records 0x560..0x59A0 give 2697 records, which is about **1348 physics ticks ≈ 53.9 s** at 25 Hz.
  The emulator agrees: playback ran from vblank 5998 to 8690, about 2692 vblanks.
* For a 25 Hz reimplementation, use record `1 + 2·n` (or `2·n`, which is the same values) for tick n.

## 4. Start, end and loop

* Attract mode is game type `0x800C3B38 = 1`, sub-type `0x800C3B3C = 0`. It starts after about 120 s
  of idling on the title. The replay player is armed (mode 3) by `0x8004A238`, called from `0x8006050C`.
* **Level:** `0x800C3B40 = 15` and `0x800C3B3C = 0`. Type 0 has no level-name table, so the default
  **`DATA\P1C\HOV3.WAD`** is used. The images come from `DATA\IMAGES\GI_DEMO.WAD`.
* **Chopper:** `0x800C3B44 = 4` → **`DATA\CHOPPER\CHOP04D.WAD`**.
* **End:** once the cursor reaches ≥ 0x574B, a fade-out starts (`0x80050518`). At ≥ 0x59A1 the
  cursor is cleared, mode goes back to 1 (idle), and the level exit routine `0x80010BB0` returns to
  the title/menu. Pressing any button (edge bits 0x3FFF0000 on pad 0 or pad 1) also ends the demo
  immediately in the same way.
* **Loop:** after the title idles again (about 56 s in the emulator run), the demo restarts from
  offset 0: the snapshot is restored and the inputs are identical.

## 5. Verification

The emulator script `scratchpad/vcr/watch.lua` hooks after the pad read at `0x80017FA8` during the
attract demo. It logged 1903 physics ticks. On **all 1903**, the live pad bytes 4..7 matched the
decoded record at `cursor/8 − 1`. The input globals `0x800A0028..34` matched the formulas above.
For example, at the start RY = 1 gives throttle 1.0, and LY = 255 gives pitch +1.0. The decoded
records are in `scratchpad/vcr/replay.csv`, one row per record.
