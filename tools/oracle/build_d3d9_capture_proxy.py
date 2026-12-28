#!/usr/bin/env python3
"""Build the small x86 PE D3D9 capture proxy with the host Clang and NDK LLD."""
from __future__ import annotations
import argparse
import pathlib
import shutil
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
SOURCE = ROOT / "tools/oracle/d3d9_capture_proxy.c"
DEF = ROOT / "tools/oracle/d3d9_capture_proxy.def"
KERNEL_DEF = ROOT / "tools/oracle/kernel32_capture.def"
DEFAULT_LLD = pathlib.Path.home() / "Android/Sdk/ndk/30.0.16248370/toolchains/llvm/prebuilt/linux-x86_64/bin/lld"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=pathlib.Path, default=ROOT / "build/generated/d3d9_capture_proxy.dll")
    ap.add_argument("--lld", type=pathlib.Path, default=DEFAULT_LLD)
    args = ap.parse_args()
    clang = shutil.which("clang")
    dlltool = shutil.which("llvm-dlltool")
    if not clang or not dlltool or not args.lld.is_file():
        ap.error("requires clang, llvm-dlltool, and NDK lld")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="batbricks-d3d9-hook-") as td:
        tmp = pathlib.Path(td)
        obj = tmp / "d3d9_capture_proxy.obj"
        k32 = tmp / "kernel32.lib"
        subprocess.run([clang, "--target=i686-pc-windows-msvc", "-O1", "-fno-builtin", "-fno-stack-protector", "-c", str(SOURCE), "-o", str(obj)], check=True)
        subprocess.run([dlltool, "-m", "i386", "-d", str(KERNEL_DEF), "-l", str(k32)], check=True)
        aliases = [
            "/alternatename:__imp__CreateFileA@28=__imp__CreateFileA",
            "/alternatename:__imp__CloseHandle@4=__imp__CloseHandle",
            "/alternatename:__imp__GetEnvironmentVariableA@12=__imp__GetEnvironmentVariableA",
            "/alternatename:__imp__GetProcAddress@8=__imp__GetProcAddress",
            "/alternatename:__imp__GetTickCount@0=__imp__GetTickCount",
            "/alternatename:__imp__LoadLibraryA@4=__imp__LoadLibraryA",
            "/alternatename:__imp__WriteFile@20=__imp__WriteFile",
        ]
        subprocess.run([str(args.lld), "-flavor", "link", "/dll", "/noentry", "/nodefaultlib", "/machine:x86",
                        f"/def:{DEF}", f"/out:{args.out}", *aliases, str(obj), str(k32)], check=True)
    print(f"Built x86 D3D9 capture proxy: {args.out}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
