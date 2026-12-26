#!/usr/bin/env python3
"""Verify user-supplied retail LEGO Batman files against docs/binary-manifest.json.

Read-only on retail media. Refuses unknown executable builds with their observed SHA-1.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import sys


def sha1_file(path: pathlib.Path) -> str:
    h = hashlib.sha1()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def find_case_insensitive(directory: pathlib.Path, target_name: str) -> pathlib.Path | None:
    direct = directory / target_name
    if direct.exists():
        return direct
    lower = target_name.lower()
    try:
        for entry in directory.iterdir():
            if entry.name.lower() == lower:
                return entry
    except OSError:
        return None
    return None


def candidate_dirs(base_dir: pathlib.Path) -> list[pathlib.Path]:
    dirs = [base_dir]
    try:
        for entry in sorted(base_dir.iterdir()):
            if entry.is_dir():
                dirs.append(entry)
    except OSError:
        pass
    return dirs


def candidate_exe_names(build: dict[str, object]) -> list[str]:
    names = [str(build["exe_name"])]
    for alt in build.get("alt_exe_names", []):
        if str(alt) not in names:
            names.append(str(alt))
    return names


def resolve_default_game_dir() -> pathlib.Path:
    env_dir = os.environ.get("BAT_BRICKS_GAME_DIR")
    if env_dir:
        return pathlib.Path(env_dir)
    for fallback in (pathlib.Path("orig"), pathlib.Path("game_files")):
        if fallback.exists():
            return fallback
    return pathlib.Path("orig")


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify retail LEGO Batman game files against binary-manifest.json")
    parser.add_argument(
        "--manifest",
        type=pathlib.Path,
        default=pathlib.Path("docs/binary-manifest.json"),
        help="Path to binary-manifest.json",
    )
    parser.add_argument(
        "--game-dir",
        type=pathlib.Path,
        default=None,
        help="Directory containing LEGOBatman.exe and .DAT archives (or env BAT_BRICKS_GAME_DIR / ./orig / ./game_files)",
    )
    parser.add_argument(
        "--exe-only",
        action="store_true",
        help="Only verify LEGOBatman.exe hash (skip archive/directory checks)",
    )
    args = parser.parse_args()

    if not args.manifest.exists():
        print(f"ERROR: manifest not found: {args.manifest}", file=sys.stderr)
        return 2

    manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
    accepted = manifest.get("accepted_builds", [])
    if not accepted:
        print("ERROR: manifest defines no accepted_builds", file=sys.stderr)
        return 2

    game_dir = args.game_dir if args.game_dir is not None else resolve_default_game_dir()

    if not game_dir.exists():
        print(
            f"BLOCKED_ENVIRONMENT: game directory not found: {game_dir}\n"
            "Supply your legal Steam or GOG copy via --game-dir <path> or BAT_BRICKS_GAME_DIR=<path>.",
            file=sys.stderr,
        )
        return 3

    matched_build = None
    observed_hashes: dict[str, str] = {}
    for search_dir in candidate_dirs(game_dir):
        for build in accepted:
            for exe_name in candidate_exe_names(build):
                exe_path = find_case_insensitive(search_dir, exe_name)
                if exe_path and exe_path.is_file():
                    key = str(exe_path)
                    digest = observed_hashes.get(key)
                    if digest is None:
                        digest = sha1_file(exe_path)
                        observed_hashes[key] = digest
                    if digest.lower() == build["sha1"].lower():
                        matched_build = (build, exe_path, search_dir)
                        break
            if matched_build is not None:
                break
        if matched_build is not None:
            break

    if matched_build is None:
        print("FAIL: No accepted LEGOBatman.exe build found in", game_dir, file=sys.stderr)
        if observed_hashes:
            for p, h in observed_hashes.items():
                print(f"  Observed: {p} -> SHA-1 {h}", file=sys.stderr)
        else:
            print("  Missing LEGOBatman.exe", file=sys.stderr)
        print("  Expected:", ", ".join(f"{b['id']} ({b['sha1']})" for b in accepted), file=sys.stderr)
        return 1

    build, exe_path, resolved_dir = matched_build
    print(f"PASS: Verified {exe_path} [{build['id']}] SHA-1 {build['sha1']}")

    if args.exe_only:
        return 0

    missing: list[str] = []
    for arc in build.get("required_archives", []):
        if find_case_insensitive(resolved_dir, arc) is None:
            missing.append(arc)
    for req_dir in build.get("required_dirs", []):
        found = find_case_insensitive(resolved_dir, req_dir)
        if found is None or not found.is_dir():
            missing.append(f"{req_dir}/")

    if missing:
        print(f"FAIL: Missing required game data in {resolved_dir}: {', '.join(missing)}", file=sys.stderr)
        return 1

    print(
        f"PASS: All {len(build.get('required_archives', []))} archives and "
        f"{len(build.get('required_dirs', []))} asset directories present in {resolved_dir}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
