#!/usr/bin/env python3
"""Static anti-drift linter for bat-bricks (adapted from akitaonrails/rea-research).

Enforces core 1:1 porting invariants on every `make check`:
  1. No wall-clock timers or host RNG inside simulation/hook code (outside platform boundary).
  2. No host OS `#ifdef` pollution outside `src/port/platform/`, `src/port/win32/`, `src/port/vfs/`, `src/port/memory/`.
  3. No raw 64-bit pointer truncation casts to 32-bit `HANDLE`/`HWND`/`u32` outside `HandleTable`/`NuArena`.
  4. No tautological differential tests in `tests/differential/` (every test must reference an `.oracle.` fixture or verifier).
  5. Always prints the `[NORTH STAR]` active queue item from `docs/QUEUE.md` at tail of stdout.

Usage:
  python3 tools/check_no_drift.py --sim-dir src --diff-test-dir tests/differential --queue docs/QUEUE.md
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

CPP_EXTENSIONS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp"}

# Directories permitted to contain OS-specific `#ifdef`s and host clock calls.
PLATFORM_BOUNDARY_PREFIXES = (
    "src/port/platform/",
    "src/port/win32/",
    "src/port/vfs/",
    "src/port/memory/",
    "src/port/graphics/",
    "src/port/audio/",
    "src/port/video/",
    "src/main.cpp",
)

BANNED_SIM_PATTERNS: list[tuple[str, re.Pattern[str], str]] = [
    (
        "WALL_CLOCK",
        re.compile(r"\b(SDL_GetTicks|SDL_GetTicksNS|gettimeofday|std::chrono::system_clock::now)\b"),
        "Wall-clock calls are forbidden in game simulation code; route timing through the deterministic monotonic clock in src/port/platform/.",
    ),
    (
        "HOST_RNG",
        re.compile(r"\b(std::rand|rand\s*\(|srand\s*\(|std::mt19937|std::random_device)\b"),
        "Host RNG diverges from original binary PRNG; keep original game RNG untouched.",
    ),
    (
        "OS_POLLUTION",
        re.compile(r"^\s*#\s*(?:if|ifdef|ifndef|elif)\b.*(?:_WIN32|__linux__|__ANDROID__|__APPLE__)"),
        "OS preprocessor macros must not pollute game logic; isolate in src/port/.",
    ),
]

PTR_TRUNCATION_PATTERN = re.compile(
    r"(?:reinterpret_cast|static_cast)\s*<\s*(?:uint32_t|u32|DWORD|HWND|HANDLE)\s*>\s*\(\s*(?:void\s*\*|SDL_|this\b)"
)

ORACLE_REF_PATTERN = re.compile(r"(\.oracle\.|oracle_trace|load_oracle|binary-manifest\.json|pixel_gate|compare_32_vs_64)")
UNCHECKED_QUEUE_PATTERN = re.compile(r"^\s*(?:[-*]|\d+\.)\s+\[\s\]\s+(.+)")


def print_north_star(queue_path: pathlib.Path) -> None:
    """Emit a tail-of-context reminder anchoring priority on the top unchecked queue item."""
    if not queue_path.exists():
        return
    lines = queue_path.read_text(encoding="utf-8", errors="replace").splitlines()
    for idx, line in enumerate(lines, start=1):
        m = UNCHECKED_QUEUE_PATTERN.match(line)
        if m:
            item = m.group(1).strip()
            print(f"[NORTH STAR] Active queue item ({queue_path}:L{idx}): {item}")
            print(
                "[NORTH STAR] Every tool call must unblock THIS item's gate; "
                "park side-leads as 1 line in docs/PARKING.md and keep moving."
            )
            return
    print(f"[NORTH STAR] {queue_path} has 0 unchecked items remaining. Verify final gates and docs/STATUS.md.")


def is_platform_boundary(rel_posix: str) -> bool:
    return any(rel_posix == p or rel_posix.startswith(p) for p in PLATFORM_BOUNDARY_PREFIXES)


def check_source_file(path: pathlib.Path, root: pathlib.Path) -> list[str]:
    errors: list[str] = []
    rel_posix = path.resolve().relative_to(root.resolve()).as_posix()
    in_boundary = is_platform_boundary(rel_posix)
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()

    for idx, line in enumerate(lines, start=1):
        stripped = line.strip()
        if stripped.startswith("//") or stripped.startswith("/*") or stripped.startswith("*"):
            continue
        if "no-drift: allow" in line:
            continue

        if not in_boundary:
            for code, pat, msg in BANNED_SIM_PATTERNS:
                if pat.search(line):
                    errors.append(f"{rel_posix}:{idx}: [{code}] {msg}")

        if "handle_table" not in rel_posix and "nu_arena" not in rel_posix:
            if PTR_TRUNCATION_PATTERN.search(line):
                errors.append(
                    f"{rel_posix}:{idx}: [PTR_TRUNCATION] Raw 64->32-bit pointer cast detected; use HandleTable or NuPtr32."
                )
    return errors


def check_differential_tests(diff_dir: pathlib.Path, root: pathlib.Path) -> list[str]:
    errors: list[str] = []
    if not diff_dir.exists():
        return errors
    for path in sorted(diff_dir.rglob("*")):
        if not path.is_file():
            continue
        if path.suffix not in (CPP_EXTENSIONS | {".py"}):
            continue
        if path.name.startswith("README") or path.name == "__init__.py":
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        if not ORACLE_REF_PATTERN.search(text):
            rel_posix = path.resolve().relative_to(root.resolve()).as_posix()
            errors.append(
                f"{rel_posix}: [TAUTOLOGICAL_DIFF_TEST] Differential test does not load/reference an independent oracle artifact."
            )
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Static anti-drift gate for bat-bricks")
    parser.add_argument("--root", type=pathlib.Path, default=pathlib.Path("."), help="Repository root")
    parser.add_argument("--sim-dir", type=pathlib.Path, default=pathlib.Path("src"), help="Source directory to scan")
    parser.add_argument(
        "--diff-test-dir",
        type=pathlib.Path,
        default=pathlib.Path("tests/differential"),
        help="Differential tests directory",
    )
    parser.add_argument("--queue", type=pathlib.Path, default=pathlib.Path("docs/QUEUE.md"), help="Queue file for NORTH STAR footer")
    args = parser.parse_args()

    root = args.root.resolve()
    sim_dir = (root / args.sim_dir) if not args.sim_dir.is_absolute() else args.sim_dir
    diff_dir = (root / args.diff_test_dir) if not args.diff_test_dir.is_absolute() else args.diff_test_dir
    queue_path = (root / args.queue) if not args.queue.is_absolute() else args.queue

    errors: list[str] = []
    scanned = 0
    if sim_dir.exists():
        for path in sorted(sim_dir.rglob("*")):
            if path.is_file() and path.suffix in CPP_EXTENSIONS:
                scanned += 1
                errors.extend(check_source_file(path, root))

    errors.extend(check_differential_tests(diff_dir, root))

    if errors:
        print(f"FAIL: check_no_drift found {len(errors)} violation(s) across {scanned} source file(s):", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        print_north_star(queue_path)
        return 1

    print(f"PASS: check_no_drift scanned {scanned} source file(s) with 0 drift violations.")
    print_north_star(queue_path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
