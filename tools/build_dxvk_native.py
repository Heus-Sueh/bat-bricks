#!/usr/bin/env python3
"""Deterministic out-of-tree builder for vendored third_party/dxvk (dxvk-native D3D9).

Builds `libdxvk_d3d9.so` into `build/dxvk-native-<arch>/` without modifying `third_party/dxvk/`.
Supports:
  - x86    (32-bit `-m32`, XCB + Wayland WSI, for M3 Linux x86-32 baseline)
  - x86_64 (64-bit native, SDL3 + XCB + Wayland WSI, for M4 Linux x86_64)
"""

from __future__ import annotations

import argparse
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
DXVK_SRC = ROOT / "third_party/dxvk"

X86_CROSS_FILE = """[binaries]
c = 'gcc'
cpp = 'g++'
ar = 'ar'
strip = 'strip'
pkg-config = 'pkg-config'

[built-in options]
c_args = ['-m32']
cpp_args = ['-m32']
c_link_args = ['-m32']
cpp_link_args = ['-m32']

[host_machine]
system = 'linux'
cpu_family = 'x86'
cpu = 'i686'
endian = 'little'
"""


def build_arch(arch: str, jobs: int) -> pathlib.Path:
    build_dir = ROOT / "build" / f"dxvk-native-{arch}"
    build_dir.mkdir(parents=True, exist_ok=True)

    env = os.environ.copy()
    # Prefer /usr/bin so meson/ninja work cleanly inside hermetic/sandboxed environments too.
    env["PATH"] = "/usr/bin:/bin:" + env.get("PATH", "")

    cmd = [
        "/usr/bin/meson",
        "setup",
        str(build_dir),
        str(DXVK_SRC),
        "--buildtype=release",
        "-Denable_d3d9=true",
        "-Denable_d3d8=false",
        "-Denable_d3d10=false",
        "-Denable_d3d11=false",
        "-Denable_dxgi=false",
        "-Dnative_glfw=disabled",
        "-Dnative_sdl2=disabled",
        "-Dnative_xcb=enabled",
        "-Dnative_wayland=enabled",
    ]

    if arch == "x86":
        cross_path = build_dir / "linux-x86-cross.ini"
        cross_path.write_text(X86_CROSS_FILE, encoding="utf-8")
        cmd.extend(["--cross-file", str(cross_path), "-Dnative_sdl3=disabled"])
        env["PKG_CONFIG_LIBDIR"] = "/usr/lib32/pkgconfig:/usr/share/pkgconfig"
        env["PKG_CONFIG_PATH"] = "/usr/lib32/pkgconfig"
    elif arch == "x86_64":
        cmd.append("-Dnative_sdl3=auto")
    else:
        raise ValueError(f"Unsupported arch: {arch}")

    if (build_dir / "build.ninja").exists():
        cmd.append("--reconfigure")

    print(f"[dxvk-native:{arch}] Configuring in {build_dir} ...")
    subprocess.run(cmd, env=env, check=True)

    print(f"[dxvk-native:{arch}] Building libdxvk_d3d9.so ...")
    subprocess.run(
        ["/usr/bin/ninja", "-C", str(build_dir), f"-j{jobs}"],
        env=env,
        check=True,
    )

    so_matches = sorted((build_dir / "src/d3d9").glob("libdxvk_d3d9.so*"))
    if not so_matches:
        raise FileNotFoundError(f"Expected libdxvk_d3d9.so* was not produced in {build_dir / 'src/d3d9'}")
    so_path = so_matches[0]
    size_mb = so_path.resolve().stat().st_size / (1024 * 1024)
    print(f"PASS: Built {so_path} -> {so_path.resolve().name} ({size_mb:.2f} MiB)")
    return so_path


def main() -> int:
    parser = argparse.ArgumentParser(description="Build vendored dxvk-native D3D9 shared library")
    parser.add_argument("--arch", choices=["x86", "x86_64", "all"], default="x86")
    parser.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    args = parser.parse_args()

    if not (DXVK_SRC / "meson.build").exists():
        print("FAIL: third_party/dxvk submodule not initialized.", file=sys.stderr)
        return 1

    arches = ["x86", "x86_64"] if args.arch == "all" else [args.arch]
    for arch in arches:
        build_arch(arch, args.jobs)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
