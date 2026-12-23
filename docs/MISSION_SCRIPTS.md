# Mission behaviour scripts – behavioural specification

Clean-room description of the per-level behaviour code (`CODE_*`) of
*R/C Stunt Copter* (SLES-02140). It was produced by statically analysing the
relocatable MIPS chunks in the level WADs and the EXE helpers they call. This
document states **behaviour only**: rules, numbers and order of events. It
contains no code. Where a detail could not be pinned down it is marked
*(uncertain)*.

Conventions: world units, **+Y is down** ("height" = −Y), 16.16 fixed point
(`1.0 = 0x10000`), angles 4096 = 360°. "Frame" = one call of an object's update
function. The global tick clock (`T`) is the EXE's tick counter (see §1.4).

---------------------------------------------------------------------------

## 1. Infrastructure

### 1.1 WAD records

Per script there are three consecutive records:

| type | name | body |
|---|---|---|
| 8000 | `AICHUNK Fixup` | relocation list (32-bit words) |
| 8010 | `AICHUNK Reloc Code` | position-independent image (code + data + bss) |
| 8020 | `CODE_xxx` | empty body; the record name registers the image under that behaviour name |

All three have the same info words (first word observed `0x4D2`).

### 1.2 Relocation format

The fixup list is a sequence of 32-bit words terminated by `0xFFFFFFFF`.
Each entry word = `offset | kind` (offset is a byte offset into the image,
multiple of 4; the low two bits are the kind). Relocation is always
"add the load address `B` of the image":

| kind | meaning | extra word |
|---|---|---|
| 0 | 32-bit word at offset: `w += B` | – |
| 1 | high half of a `lui`: the following word is the *full* target offset `t`; the 16-bit immediate becomes `(B + t + 0x8000) >> 16` | yes (`t`) |
| 2 | low half (`addiu`/`lw`/`sw` immediate): `imm16 += B` (low 16 bits) | – |
| 3 | `j`/`jal` target: `w += B >> 2` | – |

There is no symbol table: scripts reach the EXE only through two pointers
that the loader writes into the image header after relocation.

### 1.3 Image header

| image offset | content |
|---|---|
| +0x00 | written by loader: pointer to the **API table** (EXE `0x80092790`, ~240 function pointers) |
| +0x04 | written by loader: pointer to a global block (`0x800C1BE8`) |
| +0x08 | entry ("create") function offset (relocated, kind 0) |
| +0x0C | version word `0x00057980`; the loader complains ("CODEFIX") if it differs from the EXE's value |
| +0x10 | debug name (e.g. `_AI_HOVER`), then string constants |

The loader (record 8010 handler) applies the fixups, then the 8020 record
registers `name → entry` in the behaviour registry (the same registry also
holds ~60 built-in behaviours implemented directly in the EXE, e.g.
`CODE_AIMER`, `CODE_BULLSEYE`, `CODE_NEWBARN`, `CODE_HIT0..2`, `CODE_COW`,
`CODE_HOUSE`, `CODE_FLOOR`, `CODE_NOTHING_S`, `CODE_WINDMILL`,
`CODE_TRACTOR1`, `CODE_LTOWER`, `CODE_GRAVITY`, `CODE_CHECK1..5(_END)`,
`CODE_GEM`, `CODE_BALLOON_EASY/MED/HARD` …).

### 1.4 Object, create data and the script calling convention

* **Create**: `entry(obj, cd)` where `cd` is a copy of the 0x98-byte body of
  the `CREATE OBJECT DATA` record (10000). Relevant offsets of `cd`:

  | cd offset | field |
  |---|---|
  | 0x30/0x34/0x38 | position |
  | 0x48 | word "w18" (used as an id by some scripts, e.g. TARGET, BLUBALL) |
  | 0x4C..0x64 | `p[0]..p[6]` |
  | 0x78..0x94 | `ex[0]..ex[7]` (8 extra words) |

  Scripts often read **bytes / half-words** of these: `p5.b0` (cd+0x60),
  `p5.b1` (cd+0x61), `p5.b2` (cd+0x62), `p6.hi` (cd+0x66), `ex4.hi` (cd+0x8A),
  `ex6.hi` (cd+0x92), `ex7.hi` (cd+0x96).
* The create function allocates a private block (API `alloc`), stores it in
  `obj+0x10`, stores the per-frame update function in `obj+0x14`, and fetches
  the chopper object via the named variable `CHOPPER_DATA` (= pointer to the
  chopper struct described in PHYSICS.md; position at +0x148, velocity at
  +0x1EC).
* Object struct fields used: `+0x10` private data, `+0x14` update fn,
  `+0x21` byte (draw/sort class, often from `p6.hi` or `ex6.hi`), `+0x44`
  3×3 orientation matrix, `+0x68/+0x6C/+0x70` position (Y usually snapped to
  the terrain height at create time), `+0x74` flags (bit 0 = disabled/hidden).
  Objects have numbered **children** (sub-meshes, "actors": index 0 = main
  mesh, 1, 2 … = markers, arrows, gauges); a child is hidden by setting its
  mode byte to 7 and shown by restoring the saved mode.
* Chopper struct fields used by scripts (in addition to PHYSICS.md):
  `+0x124` orientation matrix, `+0x148` position, `+0x1EC` velocity,
  `+0x234` speed value used for speed tallies, `+0x236` (half) display value,
  `+0x240` copy of Y, `+0x318` ceiling (max-height) Y, `+0x330` accumulator
  (+= value, clamped to 256.0), `+0x3DC` state flags (see below), `+0x3E8`
  ground contact state (1 = resting on skids), `+0x4B2` HUD indicator byte,
  `+0x4B4 + 16·i` / `+0x4C0 + 16·i` bullet *i* position / active flag
  (10 bullet slots).

  `+0x3DC` bits seen: 0x01 inverted flight (used for the "terrifying" bonus),
  0x04/0x10 "on / over a pad" indications (scripts OR in 0x10 while the chopper
  is inside a pad radius), 0x08 crash request, 0x20, 0x240 splash/water crash,
  0x20000000 engine cut (out of fuel), 0xF0000000 controls locked.

* **Clock**: the tick counter advances by a per-frame delta; scripts use
  "timers" `{start, base}` (API: clear / start / stop / elapsed / restart).
  Constants show two conventions: course times are divided by **50** to get
  seconds; training lesson limits are configured in seconds and multiplied by
  **60** *(uncertain which is the true PAL rate; possibly ticks are 50 Hz and
  the training scripts keep an NTSC factor)*. Per-frame counters (hover
  countdowns, `HOVER_MATCH_SECS`) use **25 frames per second**.

### 1.5 Sequences ("which target is next")

The EXE keeps 32 **sequence groups**. Each group has `current` (init 0xFF) and
`max` (init 0) and an active bit; a 32-bit word per group is available as a
bitmask.

* `register(g, n)`: mark group *g* active; `current = min(current, n)`,
  `max = max(max, n)`.
* `advance(g)`: `current += 1`; if `current > max` (or wrapped to 0) the group
  is finished: active bit cleared, `current = 0xFF`, `max = 0`.
* `remaining(g) = max − (current − 1)`.

Almost every target object takes **group = `p5.b1`, order = `p5.b0`** and
registers itself at create time. An object is *the active target* when its
group is active and `current(g) == order` (some flags allow any order). Level
completion = **all groups finished** (checked by the start pad, §3.2).

### 1.6 Scoring ("tally") and money

Points are always reported through one EXE function `tally(type, a, b)` which
appends to / updates a per-player list of score lines (max 32 + 32 entries,
two-player aware) and **adds the computed amount to the player's earnings**
(silently when bit 0x2000 is set, otherwise with a cash-register sound in some
menu modes). `EARNINGS_GOAL` is compared with these earnings by the EXE.

`type` layout: byte 0 = line item, byte 1 = flags (0x01 → amount = `a·b`,
0x20 → silent, 0x10/0x02 display), byte 2 = section. Section label =
string #(byte2 + 11), item label = string #(byte0 + 29) of the localised
string table (`*(0x8009ECDC)`).

| byte2 | section (DE) | | byte0 | item (DE) | meaning / amount |
|---|---|---|---|---|---|
| 1 | Kurs | | 0x0F | Nicht verbrauchter Sprit | `a·b` (b = fraction 0..1) |
| 2 | Schießen | | 0x10 | Genauigkeit | `a·b` (accuracy factor) |
| 3 | Landung | | 0x15 | Durchschnittsgeschwindigkeit | running average of `b` |
| 4 | Schweben | | 0x16 | Höchstgeschwindigkeit | maximum of `b` |
| 5 | Slalom | | 0x18 / 0x19 | Durchschnittszeit / Bestzeit | times |
| 7 | Ziel | | 0x1A | Gesamtzeit | time bonus `a` |
| 8 | Ringe | | 0x1C | Durchschnittsentfernung | average distance |
| 9 | Checkpoints | | 0x1E | Gesamtdistanz | distance |
| 10 | Ballons | | 0x20 | Vollendet | `a` (target completed) |
| 14 | Tore | | 0x21 / 0x22 | Schüsse / Treffer | counters (shots / hits) |
| 16 | Fußballtore | | 0x23 | Perfekt! | `a` (bonus) |
| 17 | Stabhochsprungstangen | | 0x24 | Erschreckend! | `a` (bigger bonus) |
| | | | 0x26 | Zusatzzeit | extra time |
| | | | 0x27 | Ziele | target count |
| | | | 0x2F | Amsel! (animal names follow) | animal hit |

`tally_sum(type)` returns the summed amount/count of matching lines (used for
shots, hits, number of targets).

**Stunt combo bonus** (`combo(section, amount)`, EXE 0x80061970): called right
after most "target done" tallies. In mission/score modes, if the player is
currently performing *N* stunts (EXE stunt tracker), it shows "`amount` x N"
and adds a bonus line `section|0x202B` worth `amount·N`; for N = 2..5 the
announcer says a combo phrase.

**Accuracy factor** helper used by several scripts:
`f(d, R) = clamp(1 − d / R, 0, 1)` (d, R in world units).
Announcer reaction: `f ≥ 0.85` → praise phrases, `f < 0.15` → "poor" phrases.

### 1.7 Other EXE services used by scripts (behavioural)

| service | behaviour |
|---|---|
| named variables | get (aborts if missing), exists, create, set; level variables (record 6000) and script-made ones (`CHECK_END`, `LANDING_ACCEPTED`, `BALLOONS_POPPED`, `TILES_PAINTED`, `BULL_DIST` …) live in the same name space |
| mailboxes | `MBOX_GOAL`: create; send(name, msg-type, value); peek / receive; used between start pad, goal posts and refuel pads |
| sound | `play_sfx(id)` = HBNS bank id; `voice(id, n)` announcer phrase; `voice_random(base, &mask, n)` = one of *n* variants without repeating; "voice busy" query |
| text | font select (`LUCINDA`, `METTLER`, `TREBUCHET`), colour, position, draw left/centred/right; localised string #i |
| misc | ground height at (x, z); rand / rand mod n; vector add/sub/length/normalise; plane-side test (sign of dot product of a point relative to an object's local axis); rotation matrices; controls enable / disable; spawn object by id; "mission over" flag (no more scoring once set); global counter (`gcount`) and global timer (`gtimer`) reset/inc/restart; course number (`Course` 0..20), menu mode, skill; per-lesson best grade byte (`max(old, new)`) |

### 1.8 Sound ids referenced

| id | name | used by |
|---|---|---|
| 0x45 (69) | SLIDEW | PADSEQ |
| 0x3F, 0xE8 (232) | –, AIRBAL | TBALLN (balloon pop) |
| 0xB7 (183) | WRONG | LSTRIP |
| 0xC8 (200) | BONUS | HOVER (pad marker blink), GOALPOST |
| 0xD2 (210) | SCORE | PADCLOCK, PADSEQ |
| 0xDB (219) | WHOOSH | RINGS, RINGFREE (near miss) |
| 0xDC (220) | RING | CHECKPNT, HOOPS |
| 0xEA (234) | STAR | TRAIN_1..3 (position matched) |
| 0xFE–0x100 | PYRAMI | PYRAMID |
| 0x106 (262) | BOYSCR | BALLNKID |
| 0x10A–0x10E | DUCK1, RABBIT, PIG | TARGET (animal hit) |
| 0x10B (267) | BALLOO | BLUBALL, BALLOONS, BALLNKID |
| 0x10F (271) | HELIEX | COPTERS, ORB |
| 0x110/0x111 | ORBHIT / ORBINF | ORB |
| 0x118 (280) | CHEER | GOALPOST (goal) |
| 0x119 (281) | CROWDO | GOALPOST/POLEJUMP (post hit) |
| 0x120 (288) | SLIDEW | GATES |
| 0x128 (296) | RING3 | RINGS, RINGFREE |
| 0x129/0x12A | SPLASH | LANDING (water crash) |

---------------------------------------------------------------------------

## 2. Placement parameters per behaviour

Unless stated: **group = `p5.b1`, order = `p5.b0`**.

| behaviour | parameters |
|---|---|
| HOVER | `p2` → speed (×1.0, default 5.0; moving pads), `p3` points, `p4` flags, `p5.b2` count for random order, `ex4.hi·25` hover frames, `ex5` radius (default 280), `ex6.hi` / `ex7.hi` node index / node count (moving pads) |
| LANDING | `p1` start-pad bonus value ("unused fuel"), `p2` landing points, `p3` (`·25`) fuel/timer seed, `p4` flags, `p6.hi` time-bonus points per second, `ex4` fuel consumption scale, `ex5` radius (default 280), `ex6.hi`/`ex7.hi` node path (moving pad) |
| GOALPOST | `p3` points per goal, `p4` flags, `p5` group/order, `ex4` crossbar height, `ex5` half width, `ex6.hi`, `ex7` post distance |
| POLEJUMP | `p4` flags, `p5`, `ex4` height, `ex5` width, `ex6.hi`, `ex7.hi` |
| GATES | `p1`, `p2`, `p3` points, `p4` flags, `p5`, `ex4` gate half width, `ex5` |
| RINGS | `p3` points, `p4` flags, `p5`, `ex4` ring radius, `ex6`, `ex7` |
| CHECKPNT | `p3` points, `p4` flags, `p5`, `ex4` trigger radius (default 280) |
| BLUBALL / BALLOONS | `p3` (BALLOONS), `p4` flags, `p5`, `ex4`, `ex5` hit radius (default 125) |
| TARGET | `p0` (0 = moving animal), `p1` hit points/strength, `p2`, `p3` points, `p4` flags, `p5` (b2 = draw class), `p6.hi`, `ex4..ex7` |
| OBSTACLE | `p4` flags, `ex4.hi`, `ex5`, `ex6.hi` |

---------------------------------------------------------------------------

## 3. Behaviours

### 3.1 CODE_HOVER (hov1–5, bonus)

Private state: target state, "armed" flag, countdown, min/max/reference
height, quality.

Flags (`p4`): 0x02 random order (pick an unused order < `p5.b2` at first
update), 0x08 always active (ignore sequence), 0x10 do not register in the
sequence, 0x20 coloured pulsing marker, 0x80/0x04 visibility variants,
0x100 *moving pad* (follows `AI_NODEn` path, completes `ex7.hi` times),
0x200 spin child 2, 0x400/0x800 group bitmask bookkeeping, 0x1000 hides
child 1. Course 0 or 5 additionally sets a "tutorial" flag (extra
announcements, chopper HUD byte 0x27).

Per frame (pad is *active* = sequence current & not done):

1. Horizontal distance `d` = |(chopper.x − pad.x, chopper.z − pad.z)|.
2. If `d ≥ R` (R = `ex5`, default 280): reset (inside = 0, countdown
   disarmed, quality reset).
3. If `d < R`: mark chopper "over pad" (0x3DC |= 0x10). If not armed, arm
   when the chopper is **not on the ground**, at least **300 units above the
   terrain** and at least **200 units below the ceiling** (`chopper+0x318`);
   arming stores the reference height `h₀` and loads the countdown
   `C = ex4.hi · 25` frames (hov2: 3 → 3 s; hov1 first pad 5 s, others 1 s).
   While armed: disarm if the chopper touches ground or is above absolute
   Y −1200. Track `hmin`, `hmax` of the height, clamped to the band
   `h₀ ± 200`. The HUD hover gauge shows countdown and band.
4. Every active armed frame `C −= 1`. When `C` reaches 0:
   * quality `q = 1 − (hmax − hmin)/400` (1.0 = perfectly steady);
   * `tally(Schweben/Genauigkeit, p3, q)` → earn `p3·q`, then combo;
   * if `q == 1.0` exactly: bonus `Schweben/Perfekt! 2500`, or
     `Schweben/Erschreckend! 10000` when flying inverted;
   * advance the sequence; the pad is marked done, its marker child hidden,
     cool-down of 60 frames; the announcer comments (count of completed pads
     1..5 selects phrases).
5. Moving pads (0x100): on completion move to the next `AI_NODE` until
   `ex7.hi` nodes are done, then `tally(Schweben/Vollendet, p3, 1)` + combo.
6. Idle announcer: after 500 ticks without progress, hint phrases depending on
   the angle between chopper heading and pad direction.

hov1 note: only the first pad (group 0, order 0, 5 s) is registered; the four
"drains" carry flag 0x10 and group 3 and are never made active by the hover
script itself *(uncertain how they get activated – possibly by another
object)*. hov2 = 5 pads, group 0, orders 0..4, 3 s each, 20000 points.

### 3.2 CODE_LANDING (all mission levels)

Two roles by `order`:

**Start pad (order 0)** – creates variables `CHECK_END = 0`,
`LANDING_ACCEPTED` (flag 0x800), mailbox `MBOX_GOAL`, resets `gcount`,
restarts `gtimer` and a course timer. It also owns the **fuel** model and the
**end-of-course evaluation**:

* Fuel `F` starts at 256 (max 256). Once the chopper has moved more than 10
  units from its start position, every frame `F −= consumption(chopper,
  k)` with `k = ex4/256` (¾ of it on skill 0). Refuel messages in
  `MBOX_GOAL` add to `F`. Announcer at `F ≤ 64` ("fuel low") and `F ≤ 25`
  ("fuel critical"); at `F = 0` the engine is cut (chopper 0x3DC |=
  0x20000000). The fuel gauge is drawn each frame.
* **End**: when every sequence group is finished (or, with flag 0x80, when the
  mailbox counter reaches 0), with `t` = course seconds (ticks / 50):
  * flag 0x40 and `t < 61`: `Kurs/Gesamtzeit` bonus `(60 − t) · p6.hi`;
  * unless flags 0x82: `Landung/Nicht verbrauchter Sprit` = `p1 · F/256`.
* Flag 0x80 registers a `Kurs/Gesamtzeit` line with `p3` seconds at start.
* Flag 0x20000: water/"danger" area: if the chopper touches ground or is less
  than 50 units above the terrain inside the radius → splash (SPLASH sound,
  splash object spawned) and crash.
* Flag 0x20000 + 0x2000: while flying records chopper speed into
  `Kurs/Höchstgeschwindigkeit` (×100) and `Kurs/Durchschnittsgeschwindigkeit`
  (×10).

**Target / end pads (order ≥ 1)**:

* Active when its group is active and `current == order` (flag 0x08: any
  time; 0x10 hides the pad until active; 0x20 shows a marker).
* `d` = horizontal distance to the pad centre, `R` = `ex5` (default 280; lan1
  end pad 800).
* Inside `R` the chopper gets the pad indicator (HUD byte 0x0B, 0x3DC |=
  0x10). A **landing** is accepted when the chopper is resting on its skids
  (`+0x3E8 == 1`) for **at least 4 consecutive frames** inside `R`
  (course 11 additionally requires 400 ticks).
* On acceptance (once per pad):
  * `gcount += 1`, `gtimer` restarted;
  * if `d ≤ 25`: `Landung/Perfekt! 2500`, and `d` is treated as 0;
  * `q = f(d, R)` (1.0 at the centre), `tally(Landung/Genauigkeit, p2, q)`
    → earn `p2·q`; combo;
  * flag 0x800: sets `LANDING_ACCEPTED = 1` instead of advancing (used by
    pads that are confirmed by other objects);
  * sequence advanced, pad marked done, marker hidden.
* When the group is finished by this landing: controls are disabled,
  `CHECK_END = 2` (the EXE ends the mission), and in `SHOOTING` levels the
  shooting evaluation runs:
  `accuracy = hits / shots` (`tally_sum(Treffer)`, `tally_sum(Schüsse)`),
  `Schießen/Genauigkeit 40000 · accuracy`; if all targets were hit:
  `Perfekt! 2500` at accuracy 1.0, `Erschreckend! 5000` if accuracy > 1.0
  (multi-hits).
* Leaving the pad without landing gives a "missed" announcement; taking off
  from an accepted pad resets the landing counter.
* Flag 0x100: the pad moves along `AI_NODEn` nodes (speed 10 units/frame,
  node advance when within 15 units); a chopper standing on it is carried
  along.

lan1 ("high-speed landings"): start pad `p1 = 5000`, end pad `p2 = 50000`,
radius 800. The score is purely the accuracy formula above, measured where the
chopper *comes to rest* (it must stay on its skids 4 frames), so a fast slide
that stops near the centre scores high; plus the unused-fuel bonus.

### 3.3 CODE_GOALPOST + CODE_POLEJUMP (sla1, sla2)

Goal post pair geometry: two posts at the object's local ±`ex7` (e.g. 3000)
along its X axis, crossbar height `ex4` (1850), "width" `ex5` (1350).

* A **post hit**: chopper within 100 units horizontally of a post and lower
  than the post top − 100 → crowd "oh" (CROWDO), crash request
  (0x3DC |= 8, chopper crash routine), announcer.
* A **goal** is scored when the chopper crosses the goal plane (sign change of
  the plane-side test) between the posts (distance to the centre <
  half width) and between **crossbar − 100 and crossbar + 100** height-wise
  (i.e. through the "gap" of the goal) and the post is the active one of its
  group (the two posts alternate: orders 0/1 → "goalpost to goalpost").
* On a goal: `tally(section|Vollendet, p3=500, 1)` + combo, CHEER sound,
  trips counter += 1, trip timer restarted; per-trip time feeds
  `Durchschnittszeit` / `Bestzeit` (best = shortest trip). If the
  trip was faster than a threshold, a message is sent to `MBOX_GOAL` (+50 to
  the counter) and a `Zusatzzeit` line is added (extra time).
* The mission length (90 s on sla1/sla2) is the start pad's `p3` (= 90,
  flag 0x80 on that pad): the start pad keeps a countdown of `p3 · 25`
  frames, the extra-time messages from the goal posts are added to it, and
  the course ends when it reaches 0; the number of trips × points is the
  result.
* POLEJUMP: two poles (`ex4` height 1850, `ex5` 1400); crossing over the bar
  (plane side change while above bar height, within width) scores
  `Stabhochsprungstangen/Vollendet` + combo; touching the bar region below the
  top → CROWDO and crash. Poles alternate via the sequence group (orders 1,2
  in `p5.b1`).

### 3.4 CODE_GATES (sla3–5)

*(Medium confidence for GATES and for TARGET / ORB / COPTERS / BALLNKID in
§3.7: trigger structure inferred from the call sequence, not fully read.)*

Gate = pair of poles; gate plane = object local Z plane, half width `ex4`
(e.g. 2150 → `0x866` = 2150), `ex5` 1000.

* Crossing the plane inside the gate (|lateral offset| < half width) while the
  gate is the active one → SLIDEW sound, `tally(Tore/Genauigkeit, p3, q)` with
  `q = f(lateral offset, half width)` + combo, then speed lines
  `Tore/Durchschnittsgeschwindigkeit` and `Tore/Höchstgeschwindigkeit`.
* Order 0 is the start/finish gate: it records the lap timer (`Tore/Bestzeit`)
  and displays the current time `mm'ss.hh` and "gates passed / total".
* Missing (crossing outside) shows a wrong-way/missed hint *(details
  uncertain)*.

### 3.5 CODE_RINGS (tar1–4, bonus) and CODE_RINGFREE (ff2)

* Plane-side test against the ring's local Z axis every frame; on a **sign
  change** compute the 3-D distance `d` from the ring centre.
* If `d < r` (`ex4`, e.g. 400 or 150) and the ring is active (sequence, or
  flag 0x100 = any order, 0x20 = must be next): passed.
  * ring counter += 1, sequence advanced, flag 0x200 clears this ring's bit in
    the group word; flag 0x01 prints "YOU DID IT";
  * RING3 sound; `q = f(d, r)`; `tally(Ringe/Genauigkeit, p3, q)` → earn
    `p3·q` (25000 per ring in tar), combo; praise for `q ≥ 0.85`;
  * speed lines `Ringe/Durchschnittsgeschwindigkeit` and
    `Ringe/Höchstgeschwindigkeit` with |velocity|, weight 500;
  * 300-frame cool-down / fly-away animation.
* Sign change with `d ≥ r` but close: WHOOSH (near miss).
* RINGFREE: same detection without sequence (free order), RING3/WHOOSH.

### 3.6 CODE_CHECKPNT (tar3–5, ff3, ff8, bonus)

* Active checkpoint pulses (scale `0.75 ± ¼·sin`) on children 1 and the
  "current" marker.
* 3-D distance chopper ↔ checkpoint `< ex4` (200; default 280) while active →
  `gcount += 1`, `gtimer` restarted, RING (220) sound, children hidden,
  sequence advanced, `tally(Checkpoints/Vollendet, p3, 1)` (+combo), object
  disabled.
* Flag 0x20 = circuit: when the last order is reached the sequence pointer is
  reset (laps).
* Touching a non-active checkpoint plays a "wrong checkpoint" phrase (max
  every 300 ticks).

### 3.7 Popping / shooting targets

**CODE_BLUBALL** (sho1, trn5/6/8/9): registers `Schießen/Ziele` (count 1) at
create; maintains `BALLOONS_POPPED`, `BALLOON_BITS`, `CLOSEST_BALLOON(_ID)`,
`COPTER_VECTOR` for the HUD pointer. Each frame tests the 10 bullet slots:
bullet within `ex5` (125) of the balloon → bullet removed, BALLOO sound,
`Ballons/Vollendet 1000` + combo, `Schießen/Treffer`, and
`Schießen/Durchschnittsentfernung` (500, shot distance/128). In training
menu mode 3 the announcer counts the pops.

**CODE_BALLOONS** (ff5): free-flight balloons, touched (radius `ex5` 125,
`ex4` 280 detection) → BALLOO, popped; no tally (free flight).

**CODE_TBALLN** (trn7–9): training balloon; "BALLOON POP" on contact/shot
(AIRBAL), increments `BALLOONS_DOWNED`, publishes `BALLOON_VECTOR` /
`BALLOON_DISTANCE` for the lesson script.

**CODE_TARGET** (sho3): animals/tubes. Moving animals (`p0 = 0`) follow
`AI_NODEn` paths. Each bullet hit costs `p1` "hit points"; when destroyed:
animal sound (DUCK1/RABBIT/PIG), `Ziel/<animal>` line with `p3` points +
combo, `Ziel/Treffer`.

**CODE_ORB** (sho5, bonus): orb hit by bullets → ORBHIT; infinite/indestructible
phase ORBINF; destroyed → HELIEX, `Schießen/Treffer`, `Schießen/Vollendet` +
combo.

**CODE_COPTERS** (sho4/5): enemy copters, destroyed by bullets → HELIEX,
`Schießen/Vollendet` + combo, `Schießen/Treffer`.

**CODE_BALLNKID** (sho2): balloon held by a kid; shooting the balloon:
BALLOO, `Ballons/Vollendet` + combo, `Treffer`, `Durchschnittsentfernung`
(×1000); hitting the kid: BOYSCR.

**CODE_WACME** (sho2): end-of-level accuracy (`Schießen/Genauigkeit 60002 ·
hits/shots`), `Perfekt! 10000` for both shooting and balloons when perfect.

### 3.8 Other mission objects

*(Lower confidence: derived from the sound/tally calls, strings and parameters
only, not from a full read of the code.)*

* **CODE_OBSTACLE**: solid object; snaps to the terrain, `ex4.hi`/`ex5`
  collision size, `ex6.hi` draw class; collision makes the chopper crash
  (handled by the EXE collision with the size set here).
* **CODE_LSTRIP** (lan4, "slip strip"): landing strip of length `ex4`
  (4000) / width `ex5` (1000). Landing on it scores
  `Landung/Gesamtdistanz` with 1500 per unit of slide distance factor
  (displayed `%d.%d`), combo; `Landung/Ziele 10000` when stopping inside the
  end zone; WRONG sound when outside. Uses `CHECK_END`.
* **CODE_PYRAMID** (lan5): pyramid on top of the small pads; PYRAMI sounds
  (open/close/stuck) when the chopper lands on the matching pad.
* **CODE_PADCLOCK** (ff1): pad showing a stopwatch `mm'ss.hh`; landing starts
  /stops the clock, SCORE sound at the end (best time).
* **CODE_PADSEQ** (ff7): pads that must be landed on in sequence; SLIDEW on
  activation, SCORE when the sequence is done.
* **CODE_HOOPS** (ff2): free hoops, RING on pass.

### 3.9 Training lessons CODE_TRAIN_1 … 9 (trn1–9) and CODE_TRNTILE

Common frame: lesson state machine with intro → flying → result menu
(`TXT_END_MENU/NEXT/RETRY`), medal models (`MDL_FLYGOLD/SLVR/BRNZ`,
`MDL_STOPA*` stopwatches, `SPR_GAUGE*`), a time bar (`TIME_BAR_START_X/Y`,
`TIME_BAR_LEN`), timeout frames `FRM_TIMEOUT_GOLD/SILVER`, and
`FAILED_LESSON`. All times are read from level variables (seconds, ×60 into
ticks): `TIMEGLD`, `TIMESLV`, `TIMEBRZ`, `TIMEWRN` (warning), and for lessons
1–3 per stage `TIMEBRZ_1..3`, `TIMEWRN_END_1..3`.

**Lessons 1–3 (match the instructor)**: an instructor helicopter moves to a
position (`INST_LOC_X/Y/Z`); lesson 1 matches **height** (throttle), 2 heading
(rudder), 3 tilt/position (cyclic).
* Deviation `e = |instructor value − player value| − HOVER_MATCH_RANGE`
  (range in units, default 8). Up/down arrows (`MDL_ARROWUP/DN`) show
  `clamp(e/16 + 1, 1, 5)` arrows in the direction to correct.
* A position is **matched** when `e ≤ 0` continuously for
  `HOVER_MATCH_SECS · 25` frames (default 120 frames) → STAR sound, the
  matching time `t_i` for this position is stored, next position.
* After **6 positions**: per position rating `r_i = [t_i > TIMEGLD] +
  [t_i > TIMESLV]` (0..2); total `S = Σ(3 − r_i)` (6..18); final grade
  `G = ⌊(S + 3)/6⌋` (1 = bronze, 2 = silver, 3 = gold); the best grade per
  lesson is kept (`max`). The result screen `FRM_TRN_GRADE` shows the per
  position marks *(letter mapping A–F not verified)*. Exceeding the stage
  limits `TIMEBRZ_n` fails the lesson (`FAILED_LESSON`).

**Lesson 4 (tiles)**: `CODE_TRNTILE` tiles on a grid (`GRID_X/Z_POS_CENTER`,
sprites `SPR_TESTSQUARE%02d`); hovering over a tile "paints" it
(`TILE_BITS`, `TILES_PAINTED`, sound per tile). Medal by time to paint all
tiles vs `TIMEGLD/SLV/BRZ`, warnings `TIMEWRN_SLV/BRZ/END`.

**Lessons 5–6 (shoot balloons)**: uses `BLUBALL` balloons
(`BALLOONS_POPPED`, pointer `SHOOT_ME_PTR`, `SPR_BALLOON0..7` progress);
medal by time to pop all.

**Lessons 7–9 (pop balloons by flying)**: `TBALLN` balloons
(`BALLOONS_DOWNED`, `BALLOON_VECTOR`, `BALLOON_DISTANCE`); medal by time.

In all lessons: finishing before `TIMEGLD` → gold, before `TIMESLV` → silver,
before `TIMEBRZ` → bronze, else failed; the time bar colour changes at the
`TIMEWRN_*` marks.

### 3.10 Lesson 10 – the barn (EXE built-ins)

`CODE_AIMER`, `CODE_BULLSEYE`, `CODE_NEWBARN`, `CODE_HIT0..2` are EXE
behaviours. The aim mark is published as `BARN_AIM_MARK_X/Y/Z`. When the shot
object hits the barn wall, the impact point relative to the mark (mark Y −
345) gives a distance `D` (units, capped at 300); score
`(75 − D/4)² · (speed factor)`. Messages: `D < 50` "BULLS EYE!", `< 150`
"ALMOST A BULLSEYE!", `< 310` intermediate, `< 420` "ALMOST THERE!",
otherwise "NEXT TIME, GO FOR THE BULLS EYE". Results go to the variables
`BULL_DIST`, `BULL_SPEED`, `BULL_SCORE` (shown as DISTANCE / SPEED / SCORE).
*(Exact speed factor uncertain.)*

---------------------------------------------------------------------------

## 4. Mission end and medals (summary)

* Course end is driven by the **start landing pad**: all sequence groups
  finished (every registered target done) → the final landing on the end pad
  disables the controls and sets `CHECK_END = 2`; the EXE then shows the tally
  (`TALLY_SCORE_ON`). Timed courses (goalposts) end when the start pad's
  countdown expires.
* Money = sum of all tally amounts; mission success when earnings ≥
  `EARNINGS_GOAL` (EXE). Medals in training: time vs `TIMEGLD/SLV/BRZ`.
* A crash (EXE) ends the attempt; scripts trigger crashes for post hits and
  water.

## 5. Analysis tooling

Scripts used for this analysis (not part of the project) were kept in the
analysis scratchpad: relocation applier + annotating disassembler, API table
dump, tally/sound call extractor.
