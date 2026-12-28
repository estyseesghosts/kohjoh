# Widescreen: per-screen state (issue #17)

Built-in rows: `src/game/kj_layouts.c` (ported from Unown's
`ss3ds_widelayouts.h`). Engine: `engine/src/graphics/layout/` (issue #16).
Development override: `sdmc:/3ds/kohjoh/wide_layouts.txt` (Unown's format;
see `engine/src/graphics/layout/override.c`), loaded only in builds that define
`KJ_DEV_BUILD`. Kohjoh's shipping builds do not define it, so a stray file on
SD cannot take them over. A screen listed in an override build uses only its
override rows; the log line `[layout] ...: N screens, N rows, N lines ignored`
reports the parse. Diagnostic builds log `layout segments` and count affine
BGs under a layout as `unsupported`.

States: not attempted / basic edge fill / layout implemented / side rules / O3DS verified.

| Screen | Top engine | Rows | State | Evidence (LOTUS kj-prof, 2026-11-17) |
| --- | --- | --- | --- | --- |
| party | B | 6 | layout implemented | panel to both edges, wave continued (`worklog/2026-11-17-party-wide.png`) |
| summary | A | 24 | layout implemented | memo panel widened, dotted lines continued, name/sprite/3D at right edge (`...summary-wide.png`) |
| bag | A | 6 | layout implemented | bands and description bar to both edges; pocket switching leaves the top stable (`...wide-bag17.png`) |
| pokegear (phone, map, config) | B | 3 | layout implemented | backdrop opens at its level middle; windows stay DS width; phone text missing is #1 (`...wide-gear17.png`, `...wide-gearmap.png`, `...wide-gearcfg.png`); radio tab not unlocked on the test save |
| trainercard | A | 4 | layout implemented | pattern wraps, badge band runs on, tab at left edge; the card's front/back flip is on the lower screen and leaves the top unchanged (`...wide-tcard.png`) |
| options | A/B | 1 | layout implemented | backdrop map wraps, dither continuous to both edges (`...wide-options.png`) |
| pcbox | B | 5 | layout implemented | info panel flush left, title bar and panel run on; box switching (R) leaves the top stable (`...wide-pcbox.png`) |
| naming, flymap, signature | A/B | 2 | basic edge fill | not captured on the test save (needs Fly / a rename / a signature); same FILL rows as the bag's verified backdrop |
| battle (wild, single) | A | 8 | layout implemented | HP boxes to the outer edges (OBJs moved at emission, DS OAM untouched), terrain to both edges; the message box stays pillarboxed in the DS columns by design (maintainer's call, 2026-11-17; #18's full-width dialogue item is intentionally not done); a Tackle turn and the return to the field leave no stale panel (`...wide-battle.png`, `...wide-battle-turn.png`); trainer intro, double battle (opponent panels at the left edge, player panels at the right), cave and water backdrops captured via the `battle:` script line (`...wide-battle-trainer.png`, `...-double.png`, `...-cave.png`, `...-water.png`), Gym Leader (`...-gymleader.png`), Elite Four Will VS band and battle (`...wide-elite4-vs.png`, `...-elite4-battle.png`), Rocket intro dark phase (`...wide-rocket-dark.png`), Kimono Girl shoji wipe closing across 400 px (`...wide-kimono-wipe.png`); end-to-end R29 run (LOTUS, live touch input): switch Cyndaquil->Hoothoot, Poke Ball throw and breakout, Tackle until the wild Rattata faints, return to the field: no stale panel, ball or battler at any step (`...e2e-1..5-*.png`). Not covered: a player-side faint (the save's party outlevels R29) |
| field | A | 2 | layout implemented | 3D drawn wide; BG1-3 edge columns continue (encounter wipes, VS band) |
| title | B | 1 | layout implemented | BG3 sunburst drawn 5/4 wide (SCALE row; its tiles/palette animate, so no WideArt key can match), logo in the DS columns (`...wide-title.png`) |
| intro, Oak's introduction | A | 0 | side rules | `src/game/kj_sides.c` names eight layers (sky, wipe, grass, village, four plain backdrops); the engine continues them from their own tiles at any scroll or fade. LOTUS only, 2026-12-23. Intro shots with per-line register changes keep the DS picture |
| pokedex | A/B | 1 | basic edge fill | left continues column 0, right column 250 (column 255 is a dark border strip); centre unchanged, margins red both sides, right slightly darker (`2026-11-17-wide-pokedex.png`); list and detail pages not captured |
| hall of fame | B | 2 | basic edge fill | host-implemented `BACKDROP_SIDES` from `HallOfFameShowcase_Init` (`SUB_MAIN`, SUB1 screen) and `RegisterHallOfFame_Init` (`MAIN_SUB`); no capture yet |
| mystery gift | B | 2 | basic edge fill | host-implemented `BACKDROP_SIDES` from `gApp_MainMenu_SelectOption_MysteryGift` (inherits `SUB_MAIN` from `main_menu.c:771`, SUB1 screen); no capture yet |
| poke walker | B | 2 | basic edge fill | host-implemented `BACKDROP_SIDES` from `PokewalkerApp_InitBgs` (`SUB_MAIN`, SUB2 backdrop, SUB1 scrolls); no capture yet |
| voltorb flip | B | 2 | basic edge fill | host-implemented `BACKDROP_SIDES` from `VoltorbFlip_CreateOverlayData` (`SUB_MAIN`, SUB0 grid, SUB1 windows); no capture yet |
| safari | A/B | 2 | basic edge fill | host-implemented `BACKDROP_SIDES` for both engines: `SafariAreaCustomizer_InitBgLayers` (`SUB_MAIN`, SUB3) and `SafariDecoration_InitBgLayers` (`MAIN_SUB`, MAIN3); no capture yet |
| berry pots | B | 2 | basic edge fill | host-implemented `BACKDROP_SIDES` from `BerryPotsApp_SetupBgConfig` (`SUB_MAIN`, SUB3 screen); no capture yet |
| others | - | 0 | not attempted | DS picture centred |

Field encounter wipes (#19): the field's 3D runs wide but its 2D is the DS's
256 columns. Window wipes (trainer effects, `encounter_effect_wipe.c`) now
extend edge-touching windows over the side columns on the top screen when
BG0 is 3D. The wild-grass wipe (`encounter_effect_wild.c`, `RectTrail`) and
a Gym Leader's VS band draw into 256-column text BGs instead; the field's top
layout (`FIELD_A`) continues BG1-3's screen-edge columns over the sides, so
both reach 400 px (`...wide-wild-wipe.png`, r29 frame 6250;
`...wide-vs-wipe.png`, Falkner frame 4110). The overworld's own 2D is inset
from the edges, so its sides stay transparent (no change on the plain field).
The VS wipe's BLDY darkening runs under the same wide scissor.

Navigation verified with screen transitions in the log: field > party >
summary > party > field, field > bag > field, field > pokegear > gearphone >
pokegear > field, field > trainercard > field, field > options; no stale IDs
and no art leaking between screens. O3DS frame-interval checks need real hardware and belong to the
release gate in #21.

<a id="backlog-capture"></a>

## Backlog capture items for the K5 sitting

The six rows above are host-implemented edge fill only. Their real side rules
need LOTUS hash measurements with `debug: 0x80` in `script.txt`, which logs
`[wide art] engine E bg B tiles <hash> key <key>_<hofs>_<vofs>`
(`engine/src/graphics/g2d/g2d.c:498`). No hashes appear in this doc or in
`src/game/kj_sides.c` for these scenes; an unknown hash is a stop, not a
guess. This repository has no separate hardware checklist file, so the six
items live here.

1. `KJ_SCREEN_HALL_OF_FAME` (26): enter the Hall of Fame registration
   (`RegisterHallOfFame_Init`, engine A on top) and the Hall of Fame showcase
   (`HallOfFameShowcase_Init`, engine B on top, SUB1). Capture `debug: 0x80`
   tiles hashes for every top-screen text BG in both phases, plus a top-screen
   frame of each. Decide whether SUB1's 512x256 map continues past column 255
   and whether any panel needs MOVE/FILL or a `KJ_SIDE_*` rule.
2. `KJ_SCREEN_MYSTERY_GIFT` (27): open Mystery Gift from the main menu
   (engine B on top, SUB1 backdrop and SUB0 windows). Capture `debug: 0x80`
   top-screen hashes for both BGs and a frame of the main menu and the gift
   animation. Decide the backdrop's edge columns and whether the sparkle
   animation needs OBJS handling.
3. `KJ_SCREEN_POKE_WALKER` (28): connect the Poke Walker (engine B on top,
   SUB2 backdrop, SUB1 horizontal scroll driven by `app->subBgScrollX`).
   Capture `debug: 0x80` hashes at two different `hofs` values and a frame
   of each. Confirm `KJ_LAYOUT_SCREEN` edge fill stays fixed at the screen
   edge while SUB1 scrolls, and decide whether SUB2's 512-wide map continues.
4. `KJ_SCREEN_VOLTORB_FLIP` (29): open Voltorb Flip (engine B on top, SUB0
   grid, SUB1 windows). Capture `debug: 0x80` hashes for both BGs and a frame
   with the 5x5 grid revealed. Decide the grid's side treatment and whether
   the surrounding mask colour or a backdrop fills the margins.
5. `KJ_SCREEN_SAFARI` (30): open both Safari Zone 2D apps from the Safari
   Zone PC, `SafariAreaCustomizer_Init` (engine B on top, SUB3 backdrop) and
   `SafariDecoration_Init` (engine A on top, MAIN3 backdrop). Capture
   `debug: 0x80` hashes and a frame of each, and note the `[screen] safari` init
   pointer so the two can be separated. Both currently share ID 30.
6. `KJ_SCREEN_BERRY_POTS` (31): open Berry Pots (engine B on top, SUB3
   backdrop, SUB0 windows). Capture `debug: 0x80` hashes for both top BGs and
   a frame with the pots planted. Decide the backdrop's edge columns and
   whether the plants or pots use top-screen OBJs.

For each item, record the measured `tiles <hash>` value beside the row in
this table before changing the state past `basic edge fill`. `side_rule()`
in `engine/src/graphics/g2d/g2d.c:524` skips any screen with layout rows, so
a scene whose measured layer needs a `KJ_SIDE_*` rule in
`src/game/kj_sides.c` must drop its `BACKDROP_SIDES` rows when that rule
lands. Hardware frame-interval claims stay in the #21 release gate.
