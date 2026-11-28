# Coffeepot style compliance (cleanup-3 Task 17)

## Corrected

- `g2d.c` draw-layer comment: "must kj_g2d_run last" → "must run last".
- `g2d_layers.c`: the redundant `ext16 ? (128 << n) : (128 << n)` is now a
  single shift; both branches were byte-identical.
- Unbraced bodies now braced: the affine BG map bounds in `g2d_layers.c`, the
  G3 profile `if (outer)` and three `if (s_coarse_sample)` bodies in
  `kj_g3.c`, plus seven small bodies in the `g3_diff.c`/`sound_diff.c`
  fixtures. No semantics changed (same statements, same order).
- The retained replay comment in `kj_g3.c` no longer claims the arena and
  cache entries are owned there; they belong to `kj_g3_dl_store.c`, and cold
  formatting to `kj_g3_diag.c`.

## Naming and contracts

New subsystem-level types keep `kj_g2d_`/`kj_g3_` prefixes
(`kj_g2d_bg_cache_source`, `kj_g3_diag`); new locals are short (`d`, `src`,
`snap`, `gf`, `n`). All new exported helpers have private-header declarations
and documented results/failure contracts: `kj_g2d_band_alloc`,
`kj_g2d_bg/obj_cache_matches/keep`, `kj_g3_dl_store_*`, `kj_g3_diag_*`,
`renderer_format_probe` and `renderer_diag_log`.

## Automated checks

- `clang-format` remains pinned at 18.1.8; `tools/check_format.py` passes.
- `tools/check_unbraced.py` is a narrow regex check for an `if`/`for`/`while`
  whose condition ends on one line and whose body begins on the next. It is
  now called from `check_format.py`, so clang-format's layout check and this
  brace rule are separate checks. Vendored/decompiled trees are not scanned.
- `tools/check_headers.py` compiles the six touched private headers as
  standalone translation units after the 3DS platform headers. All six pass;
  evidence in `build/cleanup-3/check-headers-task17.log`.

Fixed-point behaviour, the bridge ABI (fixed-width types, short vs four-byte
enums) and the pinned toolchain flags were not changed. Full host gates and
all four builds pass.
