# Game mechanics

## Game structure

| Group | Levels | Content |
|---|---|---|
| Flugschule (training) | `trn1`–`trn10` | lessons with an instructor helicopter: throttle, rudder, cyclic, tiles, shooting balloons, popping balloons, the barn |
| Missionen (challenge) | `hov1–5`, `lan1–5`, `sho1–5`, `sla1–5`, `tar1–5`, `bonus` | five rows of hover, landing, shooting, slalom and target missions plus a bonus level (26 loading pictures `gi_one01..26`) |
| Freiflug (fun flight) | `ff1`–`ff10` | open courses with music, balloons, rings and checkpoints |

Levels are fully data driven: a level WAD contains its settings (variables),
the object placements with a behaviour script name and parameters, textures,
models and the terrain.

## Objects and behaviour scripts

Each placed object names a behaviour (`CODE_*`). The original implements
them as relocatable MIPS code inside the WAD; this project re-implements the
behaviour families:

| Family | Scripts | Behaviour here |
|---|---|---|
| floor | `CODE_FLOOR`, `CODE_LANDING`, `CODE_HOVER`, `CODE_PADSEQ`, `CODE_PADCLOCK`, `CODE_ISLAND` | surfaces the helicopter can stand on |
| obstacle | `CODE_OBSTACLE`, `CODE_LTOWER`, `CODE_TRACTOR1`, `CODE_WINDMILL` | solid boxes; touching one crashes the helicopter |
| hover target | `CODE_HOVER` | hover above the pad for 3 seconds (pads visited in random order) |
| landing target | `CODE_LANDING` (except the start pad) | land with all skids on the pad |
| fly-through | `CODE_RINGS`, `CODE_RINGFREE`, `CODE_CHECKPNT`, `CODE_GATES`, `CODE_GOALPOST`, `CODE_HOOPS` | pass through the object |
| pop / shoot | `CODE_BLUBALL`, `CODE_TBALLN`, `CODE_BALLOONS`, `CODE_TARGET`, `CODE_ORB` | touch it (or shoot it in `SHOOTING` levels) |
| scenery | `CODE_NOTHING_S`, `CODE_CLOUDS`, `CODE_DEBUG`, ... | drawn only |
| markers | `ENT_NODE`, `CODE_MARK`, `CODE_IBOX*` | invisible |

## Mission flow

1. Briefing with the mission text (`TXT_MISSION*` records), confirm to start.
2. "Ready? Go!" (original `READY_SHOW_TIME` / `GO_SHOW_TIME` = 30 frames).
3. Flight. The clock runs in real time (original: 50 ticks/s).
4. Success when all targets are done (and the end pad `ENT_HPADEND`, if the
   level has one, was landed on). A crash (rotor or tail touching the
   ground, or hitting an obstacle) ends the attempt after 4 seconds, as in the
   original.
5. Result: time and medal. Medals come from the level's `TIMEGLD`,
   `TIMESLV`, `TIMEBRZ` (seconds); levels without times give bronze for
   completion. Best results are saved.

## Scoring (from docs/MISSION_SCRIPTS.md)

* Hover: radius 280, more than 300 above the pad, hold `extra[4]` seconds;
  points `p3 × (1 − heightSpread/400)` (spread capped at 200).
* Landing: points `p2 × (1 − d/R)`; within 25 units of the centre +2500 "Perfekt!".
* Rings: `p3 × (1 − d/r)`; checkpoints: 3-D distance below `extra[4]`, points `p3`.
* Balloons/targets: 1000 per pop.

## Two players

The original offers a "2 Player Game" (loading picture `img_p2`); how it works
could not be derived from the data. Decision for this project: hot seat. In
the title menu "Spieler: 2"; both players fly the same level in turns, then
the result screen compares them (completed, medal, points, time).

## Known differences / TODO

* Mission details that live in the original per-level behaviour code are
  approximated (e.g. landing scores "high-speed landings", slalom "trips in
  90 seconds", the barn lesson, the training grades A–F). These are being
  refined level by level.
* Implemented: lesson grades (6 positions, rating vs TIMEGLD/TIMESLV, grade formula), lesson time limits, start pad time bonus, shooting accuracy bonus, EARNINGS_GOAL, goal-post trips with countdown (sla1/2), barn score.
* Fuel: 256 units from the start pad, used at `extra[4]`(16.16)/256 × throttle per frame once the helicopter left the start (the original's consumption function is unknown, this is an approximation); engine cut at 0; unused-fuel bonus `p1 × fuel/256`.
* Animal targets (`CODE_TARGET`) need `p1` hits and pay `p3`.
* Goal-post hits crash the helicopter.
* Stunt combo: a target completed while N stunts are in progress pays N × its points extra. The stunt definition (inverted, pirouette > 20 units/frame, flip/roll > 15 units/frame) is our own, the original tracker was not analysed.
* Attract mode: after 600 idle frames on the title the original demo replay (level3c.wad, docs/REPLAY_FORMAT.md) plays in hov3 with chop04d: start state from the snapshot, recorded stick bytes every second record per 25 Hz tick. Because the flight model is not bit-exact, the demo helicopter cannot crash. Any button returns to the title. Goal-post medal thresholds (10/6/3 trips) and the barn speed factor are own choices.
