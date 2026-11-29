# Fresh clean binaries for the two hardware checkpoints

The old `build/kj-gold-normal` / `build/kj-silver-normal` trees in the main
checkout are **stale and contaminated**: their `.build-info.txt` says
`dirty: yes` with unrelated build stamps (`6812d60-dirty`, `1044438-dirty`,
`7a98ace-dirty-prof`). They are not usable for an A/B. The packages below were
rebuilt from exact, clean source revisions in detached worktrees, with a
fresh copy of the committed 109-patch decomp stack, and copied to stable paths.

## Ready now: normal builds (the speed test per the benchmark protocol)

| Package | Source revision | Edition | `.3dsx` (use this to install) | ELF |
| --- | --- | --- | --- | --- |
| Baseline | `b58cef26145af45a1e73241f915c237ff5b13fdb` (tag `perf-repair-baseline`) | HeartGold | `build/perf-repair-fresh/baseline/gold-normal/pokeheartgold.3dsx` | `.../pokeheartgold-3ds.elf` |
| Baseline | same | SoulSilver | `build/perf-repair-fresh/baseline/silver-normal/pokesoulsilver.3dsx` | `.../pokesoulsilver-3ds.elf` |
| Candidate | `3d74565b17a36ce51fc8f80e266783772a491759` (`main`; adds the profile-only `same_words_key_miss` census) | HeartGold | `build/perf-repair-fresh/candidate/gold-normal/pokeheartgold.3dsx` | `.../pokeheartgold-3ds.elf` |
| Candidate | same | SoulSilver | `build/perf-repair-fresh/candidate/silver-normal/pokesoulsilver.3dsx` | `.../pokesoulsilver-3ds.elf` |

Each directory also contains its `.build-info.txt`. SHA-256 for all twelve
files is in `fresh-binaries.sha256`. All paths are relative to the repository
root `C:\Users\terezi\workdir\nintendo-homebrew\kohjoh`.

## Build verification

- Both worktrees were clean (`git status --porcelain` empty) at the exact
  revisions above; `python tools/game/check_patches.py` reported
  `109/109 patches applied, 0 missing` in each.
- Built sequentially with `tools/game/build_variants.py -j 32`; each
  `.build-info.txt` says `profiling: off`, `dirty: no` and the matching SHA.
- The four build logs contain **zero** `error:` and zero
  `vendored library build failed` markers.
- Baseline HeartGold `.3dsx` SHA-256 is `9809ba5a…`, byte-identical to the
  original `baseline-manifest.sha256` — the frozen baseline is reproducible.
- Normal ELF hot-function sizes (`arm-none-eabi-nm -S --size-sort`):
  baseline `execute` 0x162c, `fifo_words_impl` 0x224c, `vertex_plan` 0x58c,
  `fast_vertex` 0x55c; candidate `execute` 0x105c plus cold
  `execute_geometry_tests` 0x5bc, `fifo_words_impl` unchanged 0x224c,
  `vertex_plan` 0x58c, `fast_vertex` 0x55c.

## How to use them

Run the single protocol in `00-baseline.md` on both packages: same saved
Goldenrod position/camera, no scripted input, no CPU speedup, `field_scale=1x`,
legacy text, steady audio, at least three settled 600-submission windows in the
heavy field plus one lighter-field control. The normal build is the primary
speed test; `HGSS_PROFILE=on` builds are attribution-only. Record the actual
model — a New 3DS held at 268 MHz is a proxy, not an Old 3DS certificate.

## What the profile variant decides

The candidate profile build logs a new `[g3work]` line,
`large lists with unchanged words but a missed key N`. It reuses the `memcmp`
the engine already performs: `N` counts lists of at least 512 words whose
command bytes were byte-identical to the recording but whose dependency key
missed, so the geometry was rebuilt because state churned, not because the mesh
changed. That is the concrete Phase B premise, tested against the real scene:

- `N` large (and `block_hits` small) ⇒ identical static geometry is being
  rebuilt for lighting/texgen reasons; static retention is justified.
- `N` near zero ⇒ scenery genuinely changes each frame; do not build a cache.

This is attribution, not timing. The normal A/B remains the timing decision.
The four profile variants are in the same package (`{baseline,candidate}/{gold,silver}-prof/`)
and are included in `fresh-binaries.sha256`.
