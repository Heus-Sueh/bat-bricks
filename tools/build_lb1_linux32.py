#!/usr/bin/env python3
"""Deterministic incremental builder for the full 350-TU Linux x86-32 (`-m32`) bat-bricks-game binary.

Steps:
  1. Mirror & anchor-patch third_party/lb1/src -> build/generated/lb1_src via tools/lb1_patch.py.
  2. Emit compiler prelude & verified EXE config via tools/link_bridge.py --generate.
  3. Compile all 350 lb1 translation units incrementally into build/generated/lb1_objs/ (`-m32`).
  4. Synthesize ELF symbol bridge, PE data section backing, and IAT bindings via tools/link_bridge.py --objs-dir.
  5. Compile bridge + src/port/win32/win32_api_shim.cpp + src/lb1_entry.cpp and link
     build/linux-x86-release/bat-bricks-game against libbat_bricks_port_core.a with 0 unresolved symbols.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import os
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
UNITY_INCLUDE_RE = re.compile(r'^\s*#\s*include\s+"([^"]+\.(?:c|cpp))"', re.MULTILINE)


def find_unity_included_sources(src_root: pathlib.Path) -> set[pathlib.Path]:
    """Return all .c/.cpp paths that are #included directly by unity-build TUs in lb1."""
    included: set[pathlib.Path] = set()
    for p in src_root.rglob("*"):
        if not p.is_file() or p.suffix not in {".c", ".cpp"}:
            continue
        text = p.read_text(encoding="utf-8", errors="replace")
        for m in UNITY_INCLUDE_RE.finditer(text):
            target = (p.parent / m.group(1)).resolve()
            if target.exists():
                included.add(target)
    return included


def run_checked(cmd: list[str]) -> None:
    res = subprocess.run(cmd, cwd=ROOT)
    if res.returncode != 0:
        raise SystemExit(res.returncode)


def needs_rebuild(src: pathlib.Path, obj: pathlib.Path, extra_deps: list[pathlib.Path]) -> bool:
    if not obj.exists():
        return True
    obj_mtime = obj.stat().st_mtime
    if src.stat().st_mtime > obj_mtime:
        return True
    return any(dep.exists() and dep.stat().st_mtime > obj_mtime for dep in extra_deps)


def compile_lb1_tu(
    src: pathlib.Path,
    src_root: pathlib.Path,
    obj_root: pathlib.Path,
    prelude: pathlib.Path,
    extra_deps: list[pathlib.Path],
) -> tuple[pathlib.Path, bool, bool, str]:
    rel = src.relative_to(src_root)
    obj = obj_root / rel.with_suffix(".o")
    obj.parent.mkdir(parents=True, exist_ok=True)
    if not needs_rebuild(src, obj, extra_deps):
        return rel, True, False, ""

    is_c = src.suffix == ".c"
    cmd = [
        "clang" if is_c else "clang++",
        "-m32",
        "-malign-double",
        "-mms-bitfields",
        "-O1",
        "-c",
        "-fms-extensions",
        "-fasm-blocks",
        "-fno-strict-aliasing",
        "-fno-delete-null-pointer-checks",
        "-Wno-everything",
        "-include",
        str(prelude),
        "-I",
        str(ROOT / "src/port/win32/compat_include"),
        "-I",
        str(src_root),
        "-I",
        str(src_root / "lib/libogg/include"),
        "-I",
        str(src_root / "lib/libvorbis/include"),
        str(src),
        "-o",
        str(obj),
    ]
    if not is_c:
        cmd.insert(2, "-std=gnu++11" if src.name in {"unk_0069e110.cpp", "nu3d_pc_includes.cpp"} else "-std=gnu++98")
        if src.name not in {"unk_0069e110.cpp", "unk_006fa8f0.cpp", "nu3d_pc_includes.cpp"}:
            cmd.insert(3, "-fno-exceptions")

    r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    if r.returncode == 0:
        return rel, True, True, ""
    errs = [l for l in r.stderr.splitlines() if "error:" in l]
    return rel, False, True, errs[0] if errs else r.stderr.strip()[:300]


def main() -> int:
    parser = argparse.ArgumentParser(description="Build full 350-TU x86-32 bat-bricks-game executable")
    parser.add_argument("--game-dir", type=pathlib.Path, default=None, help="Directory with verified retail LEGOBatman.exe")
    parser.add_argument("--out", type=pathlib.Path, default=ROOT / "build/linux-x86-release/bat-bricks-game")
    parser.add_argument("--jobs", type=int, default=max(1, min(os.cpu_count() or 4, 8)))
    args = parser.parse_args()

    game_dir = args.game_dir
    if game_dir is None:
        env_dir = os.environ.get("BAT_BRICKS_GAME_DIR")
        if env_dir:
            game_dir = pathlib.Path(env_dir)
        elif (ROOT / "orig").exists():
            game_dir = ROOT / "orig"
        else:
            game_dir = ROOT / "game_files"

    gen_dir = ROOT / "build/generated"
    src_root = gen_dir / "lb1_src"
    obj_root = gen_dir / "lb1_objs"
    prelude = gen_dir / "lb1_compat_prelude.h"
    port_core_lib = ROOT / "build/linux-x86-release/libbat_bricks_port_core.a"

    if not port_core_lib.exists():
        print(f"ERROR: {port_core_lib} not found; run `make build-linux32` first.", file=sys.stderr)
        return 2

    # 1. Patch/mirror lb1 sources & emit prelude + build config
    run_checked([sys.executable, str(ROOT / "tools/lb1_patch.py")])
    run_checked(
        [
            sys.executable,
            str(ROOT / "tools/link_bridge.py"),
            "--generate",
            "--game-dir",
            str(game_dir),
            "--out-dir",
            str(gen_dir),
        ]
    )

    # 2. Compile all top-level lb1 TUs incrementally (excluding unity-#included .c/.cpp files)
    unity_included = find_unity_included_sources(src_root)
    compat_deps = [
        ROOT / "tools/build_lb1_linux32.py",
        prelude,
        gen_dir / "lb1_build_config.h",
        ROOT / "src/port/win32/compat_include/windows.h",
        ROOT / "src/port/win32/compat_include/d3d9.h",
        ROOT / "src/port/win32/compat_include/xmemory",
        *sorted(unity_included),
    ]
    tus = sorted(
        p
        for p in src_root.rglob("*")
        if p.is_file() and p.suffix in {".c", ".cpp"} and p.resolve() not in unity_included
    )
    expected_objs = {(obj_root / p.relative_to(src_root).with_suffix(".o")).resolve() for p in tus}
    if obj_root.exists():
        for stale in list(obj_root.rglob("*.o")):
            if stale.resolve() not in expected_objs:
                stale.unlink()
    compiled = 0
    rebuilt = 0
    failures: list[tuple[pathlib.Path, str]] = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        futs = [ex.submit(compile_lb1_tu, p, src_root, obj_root, prelude, compat_deps) for p in tus]
        for fut in concurrent.futures.as_completed(futs):
            rel, ok, did_build, err = fut.result()
            if ok:
                compiled += 1
                if did_build:
                    rebuilt += 1
            else:
                failures.append((rel, err))

    if failures:
        print(f"FAIL: {len(failures)}/{len(tus)} lb1 TUs failed to compile:", file=sys.stderr)
        for rel, err in sorted(failures):
            print(f"  {rel}: {err}", file=sys.stderr)
        return 1
    print(f"PASS: Compiled {compiled}/{len(tus)} lb1 x86-32 objects ({rebuilt} rebuilt)")

    # 3. Synthesize ELF symbol bridge, data section aliases, and IAT bindings
    run_checked(
        [
            sys.executable,
            str(ROOT / "tools/link_bridge.py"),
            "--generate",
            "--game-dir",
            str(game_dir),
            "--objs-dir",
            str(obj_root),
            "--out-dir",
            str(gen_dir),
        ]
    )

    # 4. Compile bridge & entry objects
    run_checked(["clang", "-m32", "-O1", "-c", str(gen_dir / "lb1_missing_data.c"), "-o", str(gen_dir / "lb1_missing_data.o")])
    run_checked(["clang", "-m32", "-c", str(gen_dir / "lb1_symbol_bridge.S"), "-o", str(gen_dir / "lb1_symbol_bridge.o")])
    run_checked(["clang", "-m32", "-O1", "-c", str(gen_dir / "lb1_iat_and_traps.c"), "-o", str(gen_dir / "lb1_iat_and_traps.o")])
    run_checked(
        [
            "clang++", "-m32", "-std=c++23", "-O1", "-DBAT_BRICKS_WITH_SDL3=1", "-c",
            "-I", str(ROOT / "src"),
            "-I", str(ROOT / "third_party/SDL/include"),
            "-I", str(ROOT / "src/port/win32/compat_include"),
            str(ROOT / "src/port/win32/win32_api_shim.cpp"),
            "-o", str(gen_dir / "win32_api_shim.o"),
        ]
    )
    run_checked(
        [
            "clang++", "-m32", "-std=c++23", "-O1", "-c",
            "-I", str(ROOT / "src"),
            str(ROOT / "src/lb1_entry.cpp"),
            "-o", str(gen_dir / "lb1_entry.o"),
        ]
    )

    # 5. Link full 350-TU executable
    all_objs = sorted(str(p) for p in obj_root.rglob("*.o"))
    vkd3d_lib = ROOT / "build/linux-x86-release/libvkd3d_shader.a"
    sdl3_lib = ROOT / "build/linux-x86-release/third_party/SDL/libSDL3.a"
    if not sdl3_lib.exists():
        print(f"ERROR: {sdl3_lib} not found; run `make build-linux32` first.", file=sys.stderr)
        return 2
    extra_libs = [str(vkd3d_lib)] if vkd3d_lib.exists() else []
    extra_libs.append(str(sdl3_lib))
    link_flags_file = gen_dir / "lb1_link_flags.txt"
    section_flags = (
        [ln.strip() for ln in link_flags_file.read_text(encoding="utf-8").splitlines() if ln.strip()]
        if link_flags_file.exists()
        else []
    )
    args.out.parent.mkdir(parents=True, exist_ok=True)
    link_cmd = [
        "clang++",
        "-m32",
        "-no-pie",
        "-Wl,--allow-multiple-definition",
        *section_flags,
        str(gen_dir / "lb1_entry.o"),
        str(gen_dir / "win32_api_shim.o"),
        str(gen_dir / "lb1_missing_data.o"),
        str(gen_dir / "lb1_symbol_bridge.o"),
        str(gen_dir / "lb1_iat_and_traps.o"),
        *all_objs,
        str(port_core_lib),
        *extra_libs,
        "-lpthread",
        "-lm",
        "-ldl",
        "-o",
        str(args.out),
    ]
    run_checked(link_cmd)
    size_mb = args.out.stat().st_size / (1024 * 1024)
    print(f"PASS: Linked {args.out} ({size_mb:.2f} MiB, 0 unresolved symbols)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
