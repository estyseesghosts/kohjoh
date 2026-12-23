"""Compiles and assembles objects, then fixes them up for the link.

Covers the incremental C/C++ compile, the ARM9 .s assembly and the passes over
the finished objects.
"""

from __future__ import annotations

import concurrent.futures
from pathlib import Path
import re
import subprocess
import sys

import hgss_aliases
import hgss_nns
import hgss_sources
import hgss_toolchain

ERROR_RE = re.compile(r"(?:^|:\s)(?:fatal )?error:")


def compile_command(cc: str, flags: list[str], src: Path, obj: Path,
                    language: str) -> list[str]:
    """One C or C++ compile. The language is explicit so a file never
    depends on its extension being recognised."""
    return [cc, *flags, "-x", language, "-c", str(src), "-o", str(obj)]


def asm_command(root: Path, src: Path, obj: Path, cc: str,
                flags: list[str], overlay_ids: Path | None = None) -> list[str]:
    """The tools/s_to_gas.py invocation that assembles one ARM9 .s file."""
    cmd = [sys.executable, str(hgss_toolchain.TOOLS / "s_to_gas.py"),
           "--root", str(root), str(src), "-o", str(obj), "--cc", cc]
    if overlay_ids is not None:
        cmd += ["--overlay-ids", str(overlay_ids)]
    cmd += ["--cflags", *flags]
    return cmd


VERSION_SECTION = ".version"
VERSION_SECTION_PORT = ".rodata.version"


def object_section_names(readelf: str, obj: Path) -> list[str]:
    """The section names of one ELF object (empty if readelf fails)."""
    proc = hgss_toolchain.run([readelf, "-SW", str(obj)])
    names = []
    for line in proc.stdout.splitlines():
        match = re.match(r"\s*\[\s*\d+\]\s+(\S+)", line)
        if match:
            names.append(match.group(1))
    return names


def align_version_section(obj: Path, readelf: str, objcopy: str) -> str:
    """Merge an input `.version` section into `.rodata` before the link.

    asm/middleware.s holds the middleware version strings in `.version`
    (0xdd bytes in HG). The linker's default script places that orphan last
    in the read-only LOAD segment, whose memory size must be 4-aligned for
    3dsxtool. Renaming the input section to `.rodata.version` makes the
    script's `*(.rodata.*)` own it, so the `.rodata` output section's own
    trailing ALIGN(4) pads the segment. The DS build keeps MWAS's section;
    this runs on the port's assembled object only.
    """
    if VERSION_SECTION not in object_section_names(readelf, obj):
        return ""
    proc = hgss_toolchain.run([objcopy,
                f"--rename-section={VERSION_SECTION}={VERSION_SECTION_PORT}",
                str(obj)])
    return proc.stdout + proc.stderr


def error_count(text: str) -> int:
    """Compiler errors in one file's output (not warnings)."""
    return sum(1 for line in text.splitlines() if ERROR_RE.search(line))


def _dep_paths(dep: Path) -> list[str]:
    text = dep.read_text(encoding="utf-8", errors="replace").replace("\\\n", " ")
    _, _, rest = text.partition(": ")
    return [t for t in rest.split() if t != "\\"]


def _native_path(p: str) -> Path:
    # GCC writes C:/... in its dependency files; MSYS Python needs /c/...
    if len(p) > 2 and p[1] == ":":
        return Path("/" + p[0].lower() + p[2:].replace("\\", "/"))
    return Path(p)


def _up_to_date(obj: Path, src: Path, dep: Path, sig: Path, signature: str) -> bool:
    try:
        if not (obj.is_file() and dep.is_file() and sig.is_file()):
            return False
        if sig.read_text(encoding="utf-8") != signature:
            return False
        built = obj.stat().st_mtime
        if src.stat().st_mtime > built:
            return False
        for d in _dep_paths(dep):
            q = _native_path(d)
            if not q.exists() or q.stat().st_mtime > built:
                return False
        return True
    except OSError:
        return False


def compile_one(cc: str, flags: list[str], src: Path, obj: Path,
                language: str, log_dir: Path, root: Path | None = None,
                alias_env: dict[str, str] | None = None,
                nm: str | None = None, readelf: str | None = None,
                out: Path | None = None
                ) -> tuple[bool, int, str]:
    obj.parent.mkdir(parents=True, exist_ok=True)
    # kohjoh: incremental. Skip when the object is newer than its source and
    # every header it read, including system-classified SDK headers, and was
    # built with the same flags. Junctions can cause GCC to classify the SDK
    # include directory as system; -MMD silently omits those dependencies.
    dep = obj.with_name(obj.name + ".d")
    sig = obj.with_name(obj.name + ".flags")
    signature = "\n".join([cc, language, *flags, "-MD"])
    if _up_to_date(obj, src, dep, sig, signature):
        return True, 0, ""
    proc = hgss_toolchain.run(compile_command(
        cc, [*flags, "-MD", "-MF", str(dep)], src, obj, language))
    if proc.returncode == 0:
        sig.write_text(signature, encoding="utf-8")
    text = proc.stdout + proc.stderr
    failures = error_count(text)
    if proc.returncode != 0 and failures == 0:
        failures = 1  # e.g. the compiler itself failed
    failed = proc.returncode != 0
    if not failed and root is not None:
        aliased, alias_text = hgss_aliases.apply_object_aliases(
            root, src, obj, alias_env, nm, readelf, out)
        if not aliased:
            text += alias_text
            failures = max(1, error_count(alias_text))
            failed = True
    if failed:
        log = log_dir / (str(obj.relative_to(log_dir.parent)) + ".log")
        log.parent.mkdir(parents=True, exist_ok=True)
        log.write_text(text, encoding="utf-8")
        return False, failures, str(log)
    return True, 0, ""


def compile_objects(cc: str, flags: list[str], sources: list[tuple[Path, Path, str]],
                    jobs: int, log_dir: Path, keep_going: bool,
                    root: Path | None = None,
                    alias_env: dict[str, str] | None = None,
                    nm: str | None = None, readelf: str | None = None,
                    out: Path | None = None
                    ) -> tuple[list[Path], list[tuple[str, int, str]]]:
    """Compile (src, obj, language) triples; return objects and failures."""
    built: list[Path] = []
    failed: list[tuple[str, int, str]] = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, jobs)) as pool:
        futures = {pool.submit(compile_one, cc, flags, src, obj, language, log_dir,
                               root, alias_env, nm, readelf, out):
                   (src, obj) for src, obj, language in sources}
        for future in concurrent.futures.as_completed(futures):
            src, obj = futures[future]
            ok, errors, log = future.result()
            if ok:
                built.append(obj)
            else:
                failed.append((str(src), errors, log))
                if not keep_going:
                    for pending in futures:
                        pending.cancel()
                    break
    built.sort()
    failed.sort()
    return built, failed


def assemble_objects(root: Path, cc: str, flags: list[str], out: Path,
                     sources: list[str], jobs: int, log_dir: Path,
                     keep_going: bool,
                     alias_env: dict[str, str] | None = None,
                     nm: str | None = None, readelf: str | None = None,
                     overlay_ids: Path | None = None,
                     objcopy: str | None = None
                     ) -> tuple[list[Path], list[tuple[str, int, str]]]:
    """Assemble every .s through tools/s_to_gas.py, then apply any sibling
    .alias-map.json (an .s can own a FUNC alias map too)."""
    built: list[Path] = []
    failed: list[tuple[str, int, str]] = []

    def one(rel: str):
        obj = hgss_sources.object_path(out, rel)
        obj.parent.mkdir(parents=True, exist_ok=True)
        proc = hgss_toolchain.run(
            asm_command(root, root / rel, obj, cc, flags, overlay_ids))
        text = proc.stdout + proc.stderr
        errors = error_count(text)
        if proc.returncode != 0 and errors == 0:
            errors = 1
        ok = proc.returncode == 0
        if ok and readelf is not None:
            align_text = align_version_section(obj, readelf, objcopy)
            if align_text:
                text += align_text
                ok = "error" not in align_text.lower()
        if (ok and objcopy is not None and Path(rel).as_posix().endswith(
                hgss_nns.NNS_VOLUME_SDK_SOURCE)):
            # See NNS_VOLUME_ALIAS_SECTION: the port supplies the real table
            # from NNS_VOLUME_PORT_SOURCE, so the empty SDK definition must go.
            strip = hgss_toolchain.run(
                [objcopy,
                 f"--remove-section={hgss_nns.NNS_VOLUME_ALIAS_SECTION}",
                 str(obj)])
            text += strip.stdout + strip.stderr
            if strip.returncode != 0:
                ok = False
                errors = 1
        if ok:
            ok, alias_text = hgss_aliases.apply_object_aliases(
                root, root / rel, obj, alias_env, nm, readelf, out)
            if not ok:
                text += alias_text
                errors = max(1, error_count(alias_text))
        return rel, obj, ok, errors, text

    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, jobs)) as pool:
        futures = {pool.submit(one, rel): rel for rel in sources}
        for future in concurrent.futures.as_completed(futures):
            rel, obj, ok, errors, text = future.result()
            if ok:
                built.append(obj)
            else:
                log = log_dir / (str(obj.relative_to(out / "obj")) + ".log")
                log.parent.mkdir(parents=True, exist_ok=True)
                log.write_text(text, encoding="utf-8")
                failed.append((rel, errors, str(log)))
                if not keep_going:
                    for pending in futures:
                        pending.cancel()
                    break
    built.sort()
    failed.sort()
    return built, failed


def weaken_duplicate_symbols(nm: str, objcopy: str, objects: list[Path],
                             out: Path) -> tuple[list[str], int]:
    """Make every symbol defined in more than one object weak, once.

    The original game is one program, so a global defined twice can only be
    a header inline (Metrowerks kept one copy; GCC exports one from every
    object that includes the header) or a symbol of two overlays that never
    coexist on the DS. Both must not stop the port's link. The Platinum
    build does the same census and weaken pass; this is the HGSS harness's
    copy. Returns the duplicate names and how many objects were touched.

    nm is run on batches of files, not one process per object: spawning
    hundreds of children from a thread pool deadlocked once under the
    container's emulation.
    """
    defs: dict[str, list[Path]] = {}
    batch = 100
    for start in range(0, len(objects), batch):
        chunk = objects[start:start + batch]
        proc = subprocess.run([nm, "-g", "--defined-only",
                               *[str(obj) for obj in chunk]],
                              capture_output=True, text=True)
        current: Path | None = chunk[0] if len(chunk) == 1 else None
        for line in proc.stdout.splitlines():
            parts = line.split()
            if line.endswith(":") and len(parts) == 1:
                name = line[:-1]
                current = next((o for o in chunk if str(o) == name), None)
                continue
            if current is not None and len(parts) == 3 and parts[1] in "TDBR":
                defs.setdefault(parts[2], []).append(current)
    duplicates = sorted(name for name, owners in defs.items() if len(owners) > 1)
    if not duplicates:
        return [], 0
    symfile = out / "gen" / "duplicate_symbols.txt"
    symfile.write_text("\n".join(duplicates) + "\n", encoding="utf-8")
    affected = sorted({obj for name in duplicates for obj in defs[name]})
    for obj in affected:
        subprocess.run([objcopy, f"--weaken-symbols={symfile}", str(obj)],
                       check=False, capture_output=True)
    return duplicates, len(affected)
