#!/usr/bin/env python3
"""Differential Recipe 3 .DAT / .gsc / .an3 archive integrity test.

Compares the independent clean-room oracle (`build/generated/dat_oracle.oracle.json`)
against the compiled decompiled `lb1` LZ2K decompressor (`ExplodeBufferNoHeader`) +
`src/port/win32/` CreateFileA/ReadFile/VFS layer inside `bat-bricks-game` across all 7
`.DAT` archives, including a mandatory negative control (corrupted SHA-256 must fail).
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]


def resolve_game_dir(arg_dir: pathlib.Path | None) -> pathlib.Path | None:
    if arg_dir is not None and arg_dir.exists():
        return arg_dir
    env = os.environ.get("BAT_BRICKS_GAME_DIR")
    if env and pathlib.Path(env).exists():
        return pathlib.Path(env)
    for base in (ROOT / "orig", ROOT / "game_files"):
        if not base.exists():
            continue
        if (base / "GAME.DAT").exists():
            return base
        for sub in sorted(base.iterdir()):
            if sub.is_dir() and (sub / "GAME.DAT").exists():
                return sub
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description="Recipe 3 .DAT differential parity test")
    parser.add_argument("--game-dir", type=pathlib.Path, default=None)
    parser.add_argument(
        "--oracle",
        type=pathlib.Path,
        default=ROOT / "build/generated/dat_oracle.oracle.json",
    )
    parser.add_argument(
        "--game-bin",
        type=pathlib.Path,
        default=ROOT / "build/linux-x86-release/bat-bricks-game",
    )
    parser.add_argument(
        "--all-files",
        action="store_true",
        help="Verify 100%% of all 10,645 files via lb1 (default: 100%% of all 442 LZ2K + all 279 HERO/VILLAIN .gsc + sampled raw GAME.DAT)",
    )
    args = parser.parse_args()

    game_dir = resolve_game_dir(args.game_dir)
    if game_dir is None or not args.oracle.exists() or not args.game_bin.exists():
        print(
            "SKIP: test_dat_oracle requires retail .DAT files, build/generated/dat_oracle.oracle.json, "
            "and build/linux-x86-release/bat-bricks-game (run `make test-dat-oracle`)."
        )
        return 0

    oracle = json.loads(args.oracle.read_text(encoding="utf-8"))
    assert oracle["total_archives"] == 7, f"Expected 7 archives, got {oracle['total_archives']}"
    assert oracle["total_files"] >= 10000, f"Unexpectedly low file count: {oracle['total_files']}"
    assert oracle["total_compressed_files"] > 0

    rows: list[str] = []
    for arc in oracle["archives"]:
        arc_name = arc["name"]
        for idx, f in enumerate(arc["files"]):
            # Always include 100% of all LZ2K compressed files + 100% of all HERO/VILLAIN .gsc archives;
            # include every file in GAME.DAT when --all-files is set, else every 10th raw file too.
            if args.all_files or f["flags"] != 0 or arc_name != "GAME.DAT" or (idx % 10 == 0):
                rows.append(
                    f"{arc_name}\t{f['path']}\t{f['flags']}\t{f['offset']}\t{f['packed']}\t{f['unpacked']}\t{f['sha256']}"
                )

    with tempfile.TemporaryDirectory() as tmp:
        tsv_ok = pathlib.Path(tmp) / "dat_parity.oracle.tsv"
        tsv_ok.write_text("\n".join(rows) + "\n", encoding="utf-8")

        res = subprocess.run(
            [str(args.game_bin), "--game-dir", str(game_dir), "--dat-oracle-diff", str(tsv_ok)],
            capture_output=True,
            text=True,
        )
        if res.returncode != 0:
            print(res.stdout)
            print(res.stderr, file=sys.stderr)
            return 1
        print(res.stdout.strip())

        # Mandatory negative control: corrupt 1 nibble of SHA-256 on first LZ2K entry -> MUST FAIL!
        bad_rows = [rows[0]]
        parts = bad_rows[0].split("\t")
        parts[-1] = ("0" if parts[-1][0] != "0" else "1") + parts[-1][1:]
        bad_rows[0] = "\t".join(parts)
        tsv_bad = pathlib.Path(tmp) / "dat_parity_corrupt.oracle.tsv"
        tsv_bad.write_text("\n".join(bad_rows) + "\n", encoding="utf-8")

        bad_res = subprocess.run(
            [str(args.game_bin), "--game-dir", str(game_dir), "--dat-oracle-diff", str(tsv_bad)],
            capture_output=True,
            text=True,
        )
        assert bad_res.returncode == 1, f"Negative control failed: expected rc=1, got {bad_res.returncode}"

    print(
        f"PASS: test_dat_oracle (7/7 archives, {oracle['total_files']} oracle files, "
        f"{len(rows)} lb1 differential files verified 1:1 + negative control PASS)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
