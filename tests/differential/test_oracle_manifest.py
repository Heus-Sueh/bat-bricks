#!/usr/bin/env python3
"""Differential oracle contract check (validates binary-manifest.json & pixel_gate.py P6 PPM oracle)."""

from __future__ import annotations

import json
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]


def write_ppm(path: pathlib.Path, rgb: bytes) -> None:
    path.write_bytes(b"P6\n2 2\n255\n" + rgb)


def main() -> int:
    manifest = json.loads((ROOT / "docs" / "binary-manifest.json").read_text(encoding="utf-8"))
    builds = manifest.get("accepted_builds", [])
    assert builds and builds[0]["sha1"] == "ed6c37c5b896c0b91d90ebeebfe770c9a9630d32"

    # Negative + positive control for Recipe 4 pixel_gate.py using synthetic *.oracle.ppm fixtures.
    with tempfile.TemporaryDirectory() as tmp:
        ref_dir = pathlib.Path(tmp) / "ref"
        cand_dir = pathlib.Path(tmp) / "cand"
        ref_dir.mkdir()
        cand_dir.mkdir()

        base = bytes([10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120])
        within_tol = bytes([11, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120])
        diverged = bytes([250, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120])

        write_ppm(ref_dir / "S-01.oracle.ppm", base)
        write_ppm(cand_dir / "S-01.ppm", within_tol)

        ok_res = subprocess.run(
            [sys.executable, str(ROOT / "tools/oracle/pixel_gate.py"), "--ref-dir", str(ref_dir), "--cand-dir", str(cand_dir)],
            capture_output=True,
            text=True,
        )
        assert ok_res.returncode == 0, f"Expected pixel_gate PASS, got: {ok_res.stdout} {ok_res.stderr}"

        # Negative control: diverged pixel must fail pixel_gate.py!
        write_ppm(cand_dir / "S-01.ppm", diverged)
        fail_res = subprocess.run(
            [sys.executable, str(ROOT / "tools/oracle/pixel_gate.py"), "--ref-dir", str(ref_dir), "--cand-dir", str(cand_dir)],
            capture_output=True,
            text=True,
        )
        assert fail_res.returncode == 1, f"Expected pixel_gate FAIL on diverged frame, got rc={fail_res.returncode}"

    print("PASS: test_oracle_manifest (manifest SHA-1 pinned + pixel_gate positive & negative controls)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
