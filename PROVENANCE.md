# Provenance and licences

kohjoh is a new project (GPL-3.0, see `LICENSE`). It compiles the original
game from the pret-style decompilation and replaces everything that
determined the previous ports' performance: shell, frame scheduling, 2D and
3D rendering, storage and packaging.

Imported code is kept to the **game-compile layer** that kohjoh.md section 0 asks to
reuse ("verified, minimal compatibility logic"). Every import is listed here
with its source revision; local changes are listed per import.

## Engine: pndse

`engine/` is a copy of [pndse](https://github.com/estyseesghosts/pndse),
GPL-3.0, at the commit in `engine.lock`. pndse began as this repository's own
runtime and renderer, moved out so that sinjoh can share it. Its
`PROVENANCE.md` lists where its imported parts came from. The copy is not
edited here.

## Imported

| kohjoh path | Source | Revision | Licence | Local changes |
| --- | --- | --- | --- | --- |
| `patches/NitroSDK`, `patches/NitroSystem`, `patches/pokeheartgold` (1001-1909) | hgss-3ds `patches/` | `a26c003` | GPL-3.0 | dropped 1910 (software-BG battle veto, renderer-specific); added 2001 |
| `src/compat/hgss/` | hgss-3ds `hgss/compat` | `a26c003` | GPL-3.0 | none |
| `tools/game/*.py` | hgss-3ds `tools/` | `a26c003` | GPL-3.0 | paths; bootstrap reads `upstream.lock`, generates headers in Python, refreshes MSYS copies safely; build split into DS-side/3DS-side runtimes and per-file shaders; incremental compile (-MMD + flag signatures) |
| `tools/rompack/*.py` | hgss-3ds `builder/` | `a26c003` | GPL-3.0 | none yet |

## Never in this repository

ROMs, extracted or converted game data, packs, saves, Nintendo SDK files,
built binaries (`.gitignore` blocks the common extensions).
