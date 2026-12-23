# Reverse engineering notes – R/C Stunt Copter (PAL, German, SLES-02140)

This document describes what was learned about the original disc and its
file formats. It contains **no original code and no original assets**. The
behaviour of the flight model, camera and input handling is described in
[PHYSICS.md](PHYSICS.md) and [CAMERA_AND_INPUT.md](CAMERA_AND_INPUT.md).

## 1. Method and tools

* Disc image: `R-C Stunt Copter (Germany).bin/.cue`, one MODE2/2352 track
  (748 MB). Read with our own ISO-9660 reader (`src/assets/disc_image.cpp`).
* Exploration scripts (Python, not part of the repository) were used to dump
  structures; everything that was understood was then implemented in C++.
* The executable was disassembled with Capstone (MIPS R3000, little endian)
  for **analysis only**. Algorithms were described in prose/maths in the
  documents linked above and re-implemented independently; no code was
  translated or copied.
* No emulator was used so far (no BIOS available). Open questions that need
  an emulator are listed in the respective documents.

## 2. Disc layout

The ISO-9660 root directory holds only three files:

| file | size | content |
|---|---|---|
| `SYSTEM.CNF` | 60 B | boot configuration |
| `SLES_021.40` | 578 KB | PS-X EXE, load address 0x80010000 |
| `DATA.CAT` | 621 MB | archive with all game data |

### 2.1 DATA.CAT

```
0x00 u8[4]  01 02 04 08              magic
0x04 u16    1, u16 5                 version?
0x08 u32    unknown
0x0C u32    0x800 (header block size)
0x10 u32    N = number of entries (151)
0x14 u32    size of the name table
0x18 N x { u32 byteOffset, u32 byteSize }   offsets are relative to DATA.CAT and sector aligned
.... zero terminated names; name[0] = "data.dir" (the catalog itself), name[k+1] belongs to entry k
```

Most entries are normal mode 2 form 1 data (2048 bytes per sector). Movies
(`*.STR`, MDEC video) and `xaG.cat` (XA ADPCM audio, interleaved) are stored
in form 2 sectors; the extractor keeps their raw 2336 byte sector payloads.

Entry groups (names as in the catalog):

* Levels: `trn1..10` (flight school), `hov1..5`, `lan1..5`, `sho1..5`, `sla1..5`,
  `tar1..5`, `bonus` (missions), `ff1..10` (fun flight).
* Helicopters: `chop01d..chop14d`, `chop01t`, `chop02t`, `menuchop`.
* Sound banks: `*_sfx.wad`, music: `mus_*.wad`, pictures: `gi_*.wad`, `img_*.wad`.
* Shared: `generalg.wad` (HUD sprites, shadows), `font.wad`, `menufont.wad`,
  `menu_g.wad`, `level3c.wad` (demo replay), `fpick.wad`.

The executable references them with virtual paths such as
`DATA\P1C\HOV1.WAD`, `DATA\TRN\TRN5.WAD`, `DATA\SFX\SLA3_SFX.WAD`,
`data/music/mus_ff4.wad`. The level table pairs each level with a sound bank:
levels of one kind share the bank of their first level (e.g. `sla1/2` use
`sla1_sfx`, `sla3..5` use `sla3_sfx`; fun flight: ff1/2 → ff1, ff3/4 → ff3,
ff5/6 → ffb, ff7..10 → ffp; training 1–4 → trn1, 5–9 → trn5, 10 → trna).
Helicopter table (index → file): 01d, 02d, 03d, 08d, 04d, 14d, 01t, 02t, 10d,
11d, 12d, 13d (`chop05d` is not referenced).

## 3. WAD container

Every `.wad` is a flat list of records:

```
+0x00 u32      L   (record occupies L + 4 bytes)
+0x04 u32      type
+0x08 u8[32]   info block (type specific)
+0x28 char[32] name
+0x48 ...      body
```

| type | name examples | meaning |
|---|---|---|
| 666 | GENERIC DATA | 16 bit full screen picture (320×240/256) |
| 1000 | HPAD, ROTOR | texture |
| 2524 | GENERIC DATA | sound effect bank ("HBNS" header, PSX ADPCM) |
| 2600 | GENERIC DATA | music (sequence + instruments) |
| 3000 | ENT_TREE | entity = meshes + animation |
| 4321 / 4322 | COLOR MAP / HEIGHT MAP | terrain |
| 6000 | CHOPPER_X_POS | integer variable, value = info[0] |
| 6969 | METTLER | font metrics |
| 8000/8010/8020 | AICHUNK Fixup / Reloc Code / CODE_HOVER | relocatable MIPS behaviour code (ignored, behaviour re-implemented) |
| 9876 | VCR REPLAY | recorded demo input |
| 9900 | FRM_SCORE | UI frame layouts |
| 9969 | LINE STUFF | UI lines |
| 9979 | TEXT CHUNK DATA | positioned UI text |
| 9999 | SPRITE DATA | UI sprite rectangle |
| 10000 | CREATE OBJECT DATA | object placement |

### 3.1 Texture (1000)

Body: `u32 size, u32 bpp (4|8), u32 paletteOffset (16), u32 pixelOffset`,
then 16/256 PSX colors (BGR555, bit 15 = semi transparency, 0x0000 =
transparent), then `size × size` pixels (4 bit: low nibble first).
Info word 1 = 1 for tiny single color textures.

### 3.2 Picture (666)

`u32 width (320), u32 16, u32 0, u32 pixelOffset (16)`, then width × height
16 bit colors (height = remaining / (2·width)).

### 3.3 Entity / mesh (3000)

The body is a list of chunks `{u32 type, u32 length, data}`; a new mesh starts
with chunk 1000:

| chunk | content |
|---|---|
| 1000 | `char name[32]` (MDL_*), vertex count, face count, 2 words |
| 2000 | vertices `{index, x, y, z}` (s32) |
| 4000 | bounds minX, maxX, minY, maxY, minZ, maxZ |
| 2010 | texture coordinates per vertex `{index, u, v}`, 0..255 across the texture, **U mirrored** |
| 3000 | faces `{index, a, b, c, d}` – all triangles (d = c) |
| 3010 | face texture names `{index, char[32]}` |
| 3020 | face shading: `{index, w1, w2, w3, material[9], cornerColor[3][3]}` |
| 5000, 6000, 6100, 6500, 6510, 6520 | animation (frames, nodes with 16.16 offsets) – partly decoded |
| 6999 | end |

Model coordinates are stored at **8× world scale** (the executable shifts
them right by 3). Y points down. Shading words: w2 = 1 → per corner colors
(128 = neutral), else the flat material color; w3 = blend: 0 opaque,
2 = subtractive (shadows), any other value = additive with the color scaled by
value/127 (127 for rotor discs, water, mist; 89 dust/smoke; 229 glows). The
rotor disc texture (bright quarter disc on black) only looks right additively.

The flyable helicopter is the entity with `MDL_FUSELAGE`; `MDL_MROTOR`/
`MDL_TROTOR` are the translucent "blur discs", `MDL_MROTOR1`/`MDL_TROTOR1`
the solid blades, `MDL_VSHADOW` the shadow silhouette.

### 3.4 Object placement (10000)

152 byte body = 38 words: entity name (8 words), unknown, scale xyz (16.16),
position xyz (16.16), rotation xyz (16.16, 4096 = full turn), unknown,
7 behaviour parameters, script name `CODE_*` (16 bytes), 8 more parameters.

### 3.5 Terrain (4321 / 4322)

The world is 16384 × 16384 units (−8192..8192) made of 4 × 4 tiles of 4096
units (8 × 8 cells of 512). Height map body: 16 tiles × 9 × 9 samples + 16
words (2624 bytes, per tile copy), followed by the shared 33 × 33 grid of s16
height offsets that the executable uses for collision (base floor Y = 800,
negative = higher). Each cell is two triangles split along the (1,0)–(0,1)
diagonal. The color map holds 16 × 81 words `0xCCBBGGRR` (vertex colors of the
floor tiles, CC = GPU command byte). The floor is drawn with the
`ENT_FLOOR_TEST` mesh template, one placement per tile.

### 3.6 Font (6969)

`char name[32], char texture[32], u32 count (256)`, then 256 ×
`{u8 char, u8 u0, u8 v0, u8 u1, u8 v1, u8 0, s8 yOffset, u8 advance}`.

### 3.7 UI records

* Sprite (9999): `u0, v0, u1, v1, 0, x, y, w, h` (s32), `char name[32]`, `char texture[32]`.
* Text (9979): `x, y, flag, r, g, b, ?, ?` (s32), `char text[32]` (underscore = space),
  `char name[32]`, `char font[32]`. UI coordinates are in a 640 × 480 space.

## 4. Level variables

Each level WAD starts with variables (type 6000). The ones used by the flight
code are listed in [PHYSICS.md](PHYSICS.md) §11, camera ones in
[CAMERA_AND_INPUT.md](CAMERA_AND_INPUT.md) §3.1. Mission related:
`TIMEGLD/TIMESLV/TIMEBRZ` (medal times in seconds), `TIMEWRN*`,
`HOVER_MATCH_RANGE/SECS`, `SHOOTING`, `BULLETS_AT_ONCE`, `EARNINGS_GOAL`,
`TALLY_SCORE_ON`, `SPINNING_MISSION`, `STUNT_ENABLE`, `AUTO_ON`.

## 5. Open points

* Animation chunks (5000/6xxx) are only partly understood.
* Sound bank ("HBNS") and music format: see `src/assets/vab.*` once decoded.
* The mission rules live in the per level MIPS behaviour chunks; they are
  re-implemented from the level data, texts and observed structure
  (see GAME_MECHANICS.md), not from the code.
