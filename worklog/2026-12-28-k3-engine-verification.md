# 2026-12-28: K3 verification of the arrived engine pieces

Two engine items arrived through P5 and P1 for the `11e6fd53` pin in
[engine.lock](../engine.lock). One serves kohjoh as promised. The other has
not landed in pndse yet, so K3 reports it back as an engine item rather than
inventing a port-side gate.

## Crash-handler slots: verified green

The audit's worry was that eight exception-handler stacks were consumed for the
process lifetime, leaving faults after eight cumulative threads with no report
(`engine/src/diagnostics/crash.c:30-34` as of the audit; cross-linked to R19
and the kohjoh-crash report R24 in `~/scratch/fleet-audit-ledger.md`). At the
current pin, `engine/src/diagnostics/crash.c` has 64 slots (`MAX_THREADS 64`,
`s_owner[MAX_THREADS]`) keyed by the thread's TLS handle with acquire/release
atomics. `kj_crash_install` returns early when the calling TLS already owns a
slot, `kj_crash_uninstall` releases that slot before `threadExit`, and
`engine/src/compat/nitro/src/platform/3ds.c:58,88` calls `kj_crash_uninstall`
on both thread-exit paths. `engine/src/app/main.c:170-172` installs on every
game thread through `NitroPort_PlatformThreadStarted`, and
`engine/src/app/main.c:280-284` sets `sdmc:/3ds/kohjoh/logs/crash.txt` through
`kj_crash_init` before the game starts. Nothing in kohjoh's port glue or build
flags suppresses the handler; `tools/game/hgss_target.py` does not define
`KJ_CRASH_TEST` in shipping builds.

This closes the mechanism behind the [K2 closure
record](2026-12-28-k2-crash-closure.md): a fresh fault on a current build can
write a `crash.txt` well past eight cumulative threads. It does not attribute
the old user-reported battle crashes; that item stays resumable on a fresh log
or reproduction, with no hardware claim here.

## `script.txt` dev-gate: verification gap, reported as an engine item

The audit cited `engine/src/app/main.c:205` for a stray `script.txt` taking
over shipping input, freezing the game and disabling culling. The line has
drifted to `engine/src/app/main.c:294-300`, and the gate P1 was expected to
land is **absent** from this pin. `kj_script_load(script)` runs
unconditionally in `main` (`engine/src/app/main.c:297`), and
`engine/src/app/script.c:111` parses `debug:` lines into
`kj_field_view_set_vis_cull_enabled` and
`kj_field_view_set_box_cull_enabled` with no build-mode check. Pndse's own
current `src/app/main.c:297` matches, so this is a missing P1 landing, not a
sync drift in kohjoh.

Kohjoh's shipping flags in `tools/game/hgss_target.py:17-24,153,223-225` are
`SDK_ARM9`, `SDK_TS`, `SDK_4M`, `SDK_CODE_ARM`, `SDK_FINALROM`,
`NNS_FINALROM`, `SDK_PORT_3DS`, `PM_KEEP_ASSERTS` and the edition define
(`HEARTGOLD` or `SOULSILVER`), with no dev or test macro. Once P1 adds a
gate keyed on a dev-only macro, kohjoh's shipping build keeps it closed
without port-side flag changes. Until then, a stray `sdmc:/3ds/kohjoh/script.txt`
still takes over input and culling in shipping builds.

Seam map for the engine item: `main()` in `engine/src/app/main.c:294-300`
should call `kj_script_load` only in a development build (or behind an explicit
dev flag that shipping builds never define), probably via a small
`kj_build_is_dev()` helper in `engine/src/app/main.c` or `app/script.c`.
`kj_layout_override_load` beside it is the same class and deserves the same
gate decision. No port glue can close this: the load happens before the game
starts and `kj_script_load` is a strong engine symbol.
