# Cleanup pass 3 baseline

Frozen before any continuation source change. This record covers the
correctness/decomposition plan in `docs/cleanup-3.txt`. It preserves two
distinct comparisons: `main` → original `cleanup-2` (the completed pass 2) and
original `cleanup-2` → this continuation.

## Task 01: commits and worktree

| Item | Value |
| --- | --- |
| Plan target (original `cleanup-2`) | `f1b37083d0b67c02389ae8942ab3ab555488233d` |
| Working branch | `cleanup-2` |
| Working tree | `C:\Users\terezi\workdir\nintendo-homebrew\kohjoh-cleanup-2` |
| HEAD when the baseline started | `f1b37083d0b67c02389ae8942ab3ab555488233d` |
| `git merge-base main HEAD` | `de26b3c9a97160dde9e16fb5d63b6eea5f11c0f5` |
| Merge base with `main` recorded by the plan | `de26b3c` (matches) |
| Untracked at start | `docs/cleanup-3.txt` only (the plan itself) |
| Git identity | `terezi <jules@foxtails.me>` |

The user directed the work to stay in the existing `cleanup-2` worktree rather
than creating a second continuation worktree. The uncommitted work in the
separate `main` checkout (`C:\Users\terezi\workdir\nintendo-homebrew\kohjoh`)
was never touched.

## Host gates (all passed before source changes)

Run from the worktree root on 2026-11-27 with the pinned formatter
`clang-format 18.1.8` (`C:\Users\terezi\AppData\Local\Temp\opencode\clang312-venv\Scripts\clang-format.exe`)
and devkitPro MSYS2 Python 3.14.10 / host GCC.

| Command | Result |
| --- | --- |
| `python tools/check_format.py` | exit 0 |
| `python tests/native/run_host.py` | all tests PASS; full output in `build/cleanup-3/run-host-baseline.log` |
| `python tests/native/check_hotpaths.py --reference de26b3c` | all differential modes PASS; full output in `build/cleanup-3/check-hotpaths-baseline.log` |

Differential hashes at the frozen baseline:

| Mode | Hash |
| --- | --- |
| sound | `e8bfdd766ba03a03` |
| g3 | `d511eb58d36aceeb` |
| matrix_diff | `894b2296a9950b41` |
| dl_dependencies_test (cached and uncached, before and after) | `04d5a8250aaaefff` |
| capture | `09dd42eae3a89dfb` |
| lit plans | `c79962fa0fd30bf7` |
| GPU lighting inputs | `1f3d9db83ecf0833` |
| cull (visible) | `f88f16d21d934509` |
| pure state lists | `dffafa0256256687` |

`run_host.py` additionally covers config, field view, G3 matrix/arena, layout,
world view, native text, perf accounting, texture cache, wide art, blend order,
save backend/import, touch, visibility, PICA lighting and scripted input. All
passed.

## Builds

Four variants built in sequence with
`python tools/game/build_variants.py -j 16` inside devkitPro's MSYS2 login
shell. Full log: `build/cleanup-3/build-variants-baseline.log`; per-variant
logs: `build/kj-<variant>-build.log`; collected evidence:
`build/cleanup-3/evidence.txt`. Compiler: `arm-none-eabi-gcc.exe
(devkitARM) 16.1.0`. `check_patches.py` reported 109/109 patches applied,
0 missing. No log has an `error:` or `vendored library build failed` line.
Every log has 122 warnings from the vendored `hgss_nns/snd_waveout.c`
(`loopStart`/`loopLen` may be used uninitialized); none is first-party.

| Variant | Config | `.3dsx` bytes | ELF bytes | `.3dsx` SHA-256 |
| --- | --- | ---: | ---: | --- |
| `gold-normal` | HeartGold, profiling off, defines none | 5,955,720 | 13,679,312 | `7671c582435e809908b8fb503b4daf9139f2cd64363ec3b835e300c310b3e637` |
| `gold-prof` | HeartGold, `HGSS_PROFILE=on` | 5,984,192 | 13,765,900 | `f2e744a187e5f51289506b584b8fb25f09e2b64f3fd784599c89cca66b506bbb` |
| `silver-normal` | SoulSilver, profiling off, defines none | 5,955,720 | 13,679,264 | `ba8897e812035960939544ed7856a6b25f7d7376a784536f863552102d0a169c` |
| `silver-prof` | SoulSilver, `HGSS_PROFILE=on` | 5,984,192 | 13,765,852 | `05ae45e0f0c06a17ef76f0db257c74026e22d3a7ac18ed4c6c059cbf58e8d34d` |

The `build-info.txt` sidecars record `sha: unknown`; the worktree's commit was
therefore recorded separately above rather than inferred from the artifact.

## Normal-build symbol sizes

`arm-none-eabi-nm -S --size-sort` on
`build/kj-gold-normal/pokeheartgold-3ds.elf`:

| Symbol | Bytes (hex) |
| --- | ---: |
| `NitroPort_GxFifoWords` | 0x4 |
| `kj_g3_mtx_identity` | 0x30 |
| `kj_g3_mtx_is_rotation_identity` | 0x78 |
| `kj_g3_mtx_mul` | 0xa8 |
| `kj_g3_mtx_mul_affine` | 0x11c |
| `kj_ctr_publish_frame` | 0x1a8 |
| `kj_renderer_init` | 0x1c4 |
| `kj_tex_begin_frame` | 0x21c |
| `kj_g3d_draw` | 0x2a4 |
| `kj_atlas_tile` | 0x450 |
| `fast_vertex` (local) | 0x55c |
| `kj_screen_draw` | 0x7e8 |
| `kj_tex_get` | 0x8d0 |
| `kj_text_frame` | 0x9ac |
| `execute` (local) | 0x162c |
| `fifo_words_impl` (local) | 0x2174 |

## Visual reference

The existing intro and Goldenrod captures named in
`docs/code-cleanup-acceptance.md` remain the visual reference. No new emulator
capture or O3DS timing was collected while the baseline was frozen.
