# kohjoh

a native homebrew port of pokemon heartgold and soulsilver for the original 3DS.
this is more of a proof-of-concept than a playable game. expect issues.

![kohjoh](kohjoh.png)

uses the WideArt system from [pokeplatinum-3ds](https://github.com/gabesud0/pokeplatinum-3ds) with modifications pulled from [unowncollectables port](https://github.com/unowncollectables/Pokemon-HeartGold-SoulSilver-New3ds)

should run full speed on real hardware. if you find any bugs, file an issue here or complain on discord.

this repository does not contain any unlicensed game data. 
for heartgold, you need a file with sha-1 starting with 4fcded0e2713dc03929845de...
for soulsilver, f8dc38ea20c17541a43b58c5...

- Build: [docs/building-windows.md](docs/building-windows.md)
- How it works: [docs/architecture.md](docs/architecture.md)
- Testing and profiling: [docs/testing.md](docs/testing.md), [docs/lotus.md](docs/lotus.md)
- Lessons and pitfalls: [docs/lessons.md](docs/lessons.md), [docs/troubleshooting.md](docs/troubleshooting.md)
- Design brief: [kohjoh.md](kohjoh.md); imports and licences: [PROVENANCE.md](PROVENANCE.md)
- Complain about this project: [on discord](https://discord.gg/wJNprjYCun)

GPL-3.0 (see [LICENSE](LICENSE)).

## Installation

You need a 3DS with custom firmware (Luma3DS), the Homebrew Launcher, and your own unmodified USA dump of the game (`.nds`).

The easy route is **johjoh**, the graphical installer in the same release (the `.AppImage` on Linux, the `.exe` on Windows). Add your ROM, choose the SD card, press Install. It writes the `.3dsx`, the `.pak` and a HOME Menu forwarder CIA in one step. It can also set the overworld scale and your cheats.

The manual route needs Python 3.10+ on your PC:

1. Download from the [latest release](https://github.com/estyseesghosts/kohjoh/releases/latest): `kohjoh-gold.3dsx` (HeartGold) and/or `kohjoh-silver.3dsx` (SoulSilver), and `kohjoh-asset-tools.zip`.
2. Copy the `.3dsx` into the `/3ds/` folder on your SD card, keeping its name: `/3ds/kohjoh-gold.3dsx`.
3. Unzip `kohjoh-asset-tools.zip`. On Windows, drag your `.nds` onto `prepare.bat`. Elsewhere run `python prepare.py your-game.nds`. It checks the dump, then writes a `kohjoh-data/` folder (a few seconds; the ROM is only read, and nothing is uploaded). Add `--sd E:\` (your SD card's drive or mount point) to write straight to `3ds/kohjoh/data/` on the card instead.
4. Copy the contents of `kohjoh-data/` (`heartgold.pak` and `heartgold.manifest.json`, or the `soulsilver` pair) into `/3ds/kohjoh/data/` on the SD card. Create the folders if they don't exist.
5. Launch kohjoh from the Homebrew Launcher.

Never share the `.pak` files: they contain your game's data. Saves are kept on the SD card.

To bring a save from a cart or an emulator, put it at `sdmc:/3ds/kohjoh/saves/heartgold.sav` (or `soulsilver.sav`). A raw 512 KB cart dump works as-is; a DeSmuME `.dsv` or a No$GBA `.SAV` (packed or not) is converted to the raw format the first time the game reads it, and the original is kept beside it as `heartgold.sav.orig`.

The optional CIA is a Luma3DS HOME Menu shortcut; it launches the 3DSX from that exact path and keeps saves on SD. The forwarder requires Luma3DS and has not yet been tested on hardware.

### Overworld rendering resolution

Create `sdmc:/3ds/kohjoh/config.txt` to choose how the field is rendered:

```
# Overworld rendering resolution.
# Valid values: legacy, 1x, 2x
field_scale = 1x
```

| Value | Field presentation | Interface |
| ----- | ------------------ | --------- |
| `legacy` (default) | Existing 400x240 widescreen field | Unchanged |
| `1x` | Wider, zoomed-out field at native 400x240 pixels | Unchanged |
| `2x` | 200x120 field rasterization enlarged 2x to 400x240 (chunky pixels) | Unchanged |

The file is read once at startup. Missing, malformed or unrecognised values safely use `legacy`. The setting does not affect dialogue, menus, battles, the bottom screen, saves or touch input. Details and known limitations: [FIELD_SCALING.md](docs/engineering/hgss-remaster/FIELD_SCALING.md).

### Save backups

Automatic rotating backups are on by default for both HeartGold and SoulSilver.
Before a session's first change to the save, kohjoh copies the previous image
into `sdmc:/3ds/kohjoh/backups/<edition>-<timestamp>-auto.sav`, keeps the last
five, and retries a failed copy later in the session instead of turning backups
off. Manual copies from the game's menu never expire. The live save itself uses
two checksummed generations plus the raw `.sav` mirror, and recovery consults
the backups when both generations are damaged.

Set `save_backups = off` in `sdmc:/3ds/kohjoh/cheats/cheats.txt` to opt out.
With no setting there, kohjoh writes `save_backups = on` on startup so the
Select menu and the config file agree. Port-owned config files are written
through a complete `.new` temporary before replacing the old path, so a torn
write cannot leave a half-written `cheats.txt`.

### Cheats

Tick Cheats in johjoh, or unzip `kohjoh-cheats.zip` from the release into
`sdmc:/3ds/kohjoh/`. Then turn on what you want in `cheats/cheats.txt`, one per
line. With `menu = on` you can do the rest in the game: press SELECT while you
walk around. Without the file, or with a line missing, the game plays as the original.
The file is read once at startup.

```ini
# on or off
hm_without_move = on
type_hints = on
```

There are two guides:

*   The [cheats guide](engine/cheats/README.md) lists every switch and script,
    their settings, and what they can and can't do.
*   The [scripting guide](engine/cheats/SCRIPTING.md) explains how to write your
    own.

Both say where HeartGold and SoulSilver differ from Platinum. The scripts and a
sample `cheats.txt` are in [engine/cheats](engine/cheats).
