#!/usr/bin/env python3
"""Recipe 4 Reference Pixel Gate (rea-research) for bat-bricks M3.

Compares 1x native resolution binary PPM (P6) reference frame dumps against candidate
captures across scenes S-01..S-10, enforcing max_channel_delta and pct_bad_pixels gates.
"""

from __future__ import annotations

import argparse
import pathlib
import sys


def read_ppm_p6(path: pathlib.Path) -> tuple[int, int, bytes]:
    data = path.read_bytes()
    idx = 0
    tokens: list[bytes] = []

    while len(tokens) < 4:
        while idx < len(data) and data[idx] in b" \t\r\n":
            idx += 1
        if idx < len(data) and data[idx] == ord("#"):
            while idx < len(data) and data[idx] != ord("\n"):
                idx += 1
            continue
        start = idx
        while idx < len(data) and data[idx] not in b" \t\r\n#":
            idx += 1
        tokens.append(data[start:idx])

    if tokens[0] != b"P6":
        raise ValueError(f"{path}: expected P6 binary PPM, got {tokens[0]!r}")
    width, height, maxval = int(tokens[1]), int(tokens[2]), int(tokens[3])
    if maxval != 255:
        raise ValueError(f"{path}: expected maxval 255, got {maxval}")
    if idx < len(data) and data[idx] in b" \t\r\n":
        idx += 1
    pixels = data[idx:]
    expected = width * height * 3
    if len(pixels) != expected:
        raise ValueError(f"{path}: expected {expected} RGB bytes, got {len(pixels)}")
    return width, height, pixels


def compare_frames(ref_path: pathlib.Path, cand_path: pathlib.Path, max_delta: int) -> tuple[int, float]:
    rw, rh, rpix = read_ppm_p6(ref_path)
    cw, ch, cpix = read_ppm_p6(cand_path)
    if (rw, rh) != (cw, ch):
        raise ValueError(f"Dimension mismatch: ref {rw}x{rh} vs cand {cw}x{ch}")

    total_pixels = rw * rh
    bad_pixels = 0
    worst_delta = 0
    for i in range(0, len(rpix), 3):
        dr = abs(rpix[i] - cpix[i])
        dg = abs(rpix[i + 1] - cpix[i + 1])
        db = abs(rpix[i + 2] - cpix[i + 2])
        d = max(dr, dg, db)
        if d > worst_delta:
            worst_delta = d
        if d > max_delta:
            bad_pixels += 1
    pct_bad = (bad_pixels * 100.0) / total_pixels if total_pixels else 0.0
    return worst_delta, pct_bad


def main() -> int:
    parser = argparse.ArgumentParser(description="1x Reference Pixel Gate (rea-research Recipe 4)")
    parser.add_argument("--ref-dir", type=pathlib.Path, required=True, help="Directory with reference *.oracle.ppm")
    parser.add_argument("--cand-dir", type=pathlib.Path, required=True, help="Directory with candidate *.ppm")
    parser.add_argument("--max-delta", type=int, default=1, help="Max per-channel RGB delta allowed (default: 1)")
    parser.add_argument("--max-bad-pct", type=float, default=0.05, help="Max percentage of pixels exceeding --max-delta")
    args = parser.parse_args()

    refs = sorted(args.ref_dir.glob("*.oracle.ppm"))
    if not refs:
        print(f"BLOCKED_ENVIRONMENT: No *.oracle.ppm reference captures found in {args.ref_dir}", file=sys.stderr)
        return 3

    failures = 0
    for ref in refs:
        scene_stem = ref.name.removesuffix(".oracle.ppm")
        cand = args.cand_dir / f"{scene_stem}.ppm"
        if not cand.exists():
            print(f"FAIL [{scene_stem}]: missing candidate frame {cand}", file=sys.stderr)
            failures += 1
            continue
        worst_delta, pct_bad = compare_frames(ref, cand, args.max_delta)
        ok = pct_bad <= args.max_bad_pct
        status = "PASS" if ok else "FAIL"
        print(f"{status} [{scene_stem}]: worst_channel_delta={worst_delta}, pct_bad={pct_bad:.4f}% (limit {args.max_bad_pct}%)")
        if not ok:
            failures += 1

    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
