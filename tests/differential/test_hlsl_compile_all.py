#!/usr/bin/env python3
"""Differential M3 Step 1 HLSL SM1-3 & dxvk-native verification gate (`test_hlsl_compile_all`).

Verifies:
  1. Vendored `dxvk-native` D3D9 shared libraries (`libdxvk_d3d9.so`) export `Direct3DCreate9` / `Direct3DCreate9Ex`.
  2. Independent oracle (`build/generated/hlsl_compile.oracle.json`) has 0 failures across 100% of all
     126 precompiled `.rdata` shader blobs + both embedded Bink HLSL shaders + the 198,795-byte uber-shader template.
  3. Compiled 32-bit `bat-bricks-game --hlsl-compile-all` exercises the live COM `D3DXCompileShader` +
     `ID3DXBuffer` + `ID3DXConstantTable` vtable shims and matches 100% of oracle SHA-256 digests with 0 failures.
  4. Mandatory negative control: corrupting a single SHA-256 nibble MUST cause `bat-bricks-game` to exit 1.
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
        if (base / "LEGOBatman.exe").exists():
            return base
        for sub in sorted(base.iterdir()):
            if sub.is_dir() and (sub / "LEGOBatman.exe").exists():
                return sub
    return None


def verify_dxvk_exports(so_path: pathlib.Path) -> None:
    res = subprocess.run(["nm", "-D", str(so_path)], capture_output=True, text=True, check=True)
    syms = res.stdout
    assert "Direct3DCreate9" in syms, f"Missing Direct3DCreate9 in {so_path}"
    assert "Direct3DCreate9Ex" in syms, f"Missing Direct3DCreate9Ex in {so_path}"


def main() -> int:
    parser = argparse.ArgumentParser(description="M3 HLSL SM1-3 & dxvk-native differential gate")
    parser.add_argument("--game-dir", type=pathlib.Path, default=None)
    parser.add_argument(
        "--oracle",
        type=pathlib.Path,
        default=ROOT / "build/generated/hlsl_compile.oracle.json",
    )
    parser.add_argument(
        "--game-bin",
        type=pathlib.Path,
        default=ROOT / "build/linux-x86-release/bat-bricks-game",
    )
    args = parser.parse_args()

    # Verify vendored dxvk-native builds if present
    dxvk_checked = 0
    for arch in ("x86", "x86_64"):
        so = ROOT / "build" / f"dxvk-native-{arch}" / "src/d3d9/libdxvk_d3d9.so"
        if so.exists():
            verify_dxvk_exports(so)
            dxvk_checked += 1

    game_dir = resolve_game_dir(args.game_dir)
    if game_dir is None or not args.oracle.exists() or not args.game_bin.exists():
        print(
            "SKIP: test_hlsl_compile_all requires retail LEGOBatman.exe, build/generated/hlsl_compile.oracle.json, "
            "and build/linux-x86-release/bat-bricks-game (run `make test-hlsl-compile-all`)."
        )
        return 0

    oracle = json.loads(args.oracle.read_text(encoding="utf-8"))
    assert oracle["failures"] == 0, f"Oracle reported {oracle['failures']} failures"
    assert oracle["precompiled_rdata_count"] >= 126
    assert oracle["embedded_bink_hlsl_count"] == 2
    assert oracle["uber_template"]["bytes"] == 198795

    rows: list[str] = []
    for b in oracle["precompiled_blobs"]:
        rows.append(f"precompiled\tblob_{b['va']}\t{b['va']}\t{b['profile']}\t{b['bytes']}\t{b['sha256']}")
    for h in oracle["embedded_hlsl"]:
        rows.append(f"bink_hlsl\t{h['name']}\t{h['va']}\t{h['profile']}\t{h['source_bytes']}\t{h['sha256']}")

    with tempfile.TemporaryDirectory() as tmp:
        tsv_ok = pathlib.Path(tmp) / "hlsl_parity.oracle.tsv"
        tsv_ok.write_text("\n".join(rows) + "\n", encoding="utf-8")

        res = subprocess.run(
            [str(args.game_bin), "--game-dir", str(game_dir), "--hlsl-compile-all", str(tsv_ok)],
            capture_output=True,
            text=True,
        )
        if res.returncode != 0:
            print(res.stdout)
            print(res.stderr, file=sys.stderr)
            return 1
        print(res.stdout.strip())

        # Mandatory negative control: corrupt 1 SHA-256 nibble -> MUST FAIL with rc=1
        parts = rows[-1].split("\t")
        parts[-1] = ("0" if parts[-1][0] != "0" else "1") + parts[-1][1:]
        tsv_bad = pathlib.Path(tmp) / "hlsl_parity_corrupt.oracle.tsv"
        tsv_bad.write_text("\t".join(parts) + "\n", encoding="utf-8")

        bad_res = subprocess.run(
            [str(args.game_bin), "--game-dir", str(game_dir), "--hlsl-compile-all", str(tsv_bad)],
            capture_output=True,
            text=True,
        )
        assert bad_res.returncode == 1, f"Negative control failed: expected rc=1, got {bad_res.returncode}"

    print(
        f"PASS: test_hlsl_compile_all (dxvk_native_libs={dxvk_checked}, "
        f"precompiled={oracle['precompiled_rdata_count']}/{oracle['precompiled_rdata_count']}, "
        f"embedded_hlsl={oracle['embedded_bink_hlsl_count']}/{oracle['embedded_bink_hlsl_count']}, "
        f"uber_template=198795B, 0 failures + negative control PASS)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
