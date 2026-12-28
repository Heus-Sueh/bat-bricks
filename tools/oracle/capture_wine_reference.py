#!/usr/bin/env python3
"""Capture 1x reference frames (*.oracle.ppm) from retail LEGOBatman.exe via Wine or GE-Proton.

Creates an isolated Wine/Proton prefix automatically, launches the verified retail binary
with matched DXVK/windowed settings, locates the game's X11 window (via libX11 ctypes — no
xdotool/xwininfo required), and dumps binary P6 PPM frames directly consumable by
`tools/oracle/pixel_gate.py`.

Examples:
  # Dry-run to check paths and capture tools:
  python3 tools/oracle/capture_wine_reference.py --dry-run

  # Run with GE-Proton's wine binary and capture S-01..S-03 at 5s, 11s, 18s after window creation:
  python3 tools/oracle/capture_wine_reference.py \
      --mode wine \
      --schedule S-01:5,S-02:11,S-03:18 \
      --save-png

  # Run with GE-Proton's `proton run` launcher:
  python3 tools/oracle/capture_wine_reference.py \
      --mode proton \
      --prefix build/generated/proton_prefix \
      --interval 3.0 --count 5
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.util
import hashlib
import json
import os
import pathlib
import shutil
import signal
import subprocess
import sys
import time
from dataclasses import dataclass

ROOT = pathlib.Path(__file__).resolve().parents[2]
DEFAULT_GE_PROTON_DIR = pathlib.Path.home() / ".config/heroic/tools/proton/GE-Proton-latest"
DEFAULT_WINE = DEFAULT_GE_PROTON_DIR / "files/bin/wine"
DEFAULT_PROTON = DEFAULT_GE_PROTON_DIR / "proton"
DEFAULT_GAME = pathlib.Path("game_files/LEGO-Batman-Ankergames/LEGOBatman.exe")
DEFAULT_PREFIX = pathlib.Path("build/generated/wine_prefix")
DEFAULT_OUT_DIR = pathlib.Path("build/generated/oracle_ref_frames")
DEFAULT_MANIFEST = pathlib.Path("docs/binary-manifest.json")


@dataclass(frozen=True)
class X11WindowInfo:
    wid: int
    title: str
    x: int
    y: int
    width: int
    height: int


class _XWindowAttributes(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("width", ctypes.c_int),
        ("height", ctypes.c_int),
        ("border_width", ctypes.c_int),
        ("depth", ctypes.c_int),
        ("visual", ctypes.c_void_p),
        ("root", ctypes.c_ulong),
        ("c_class", ctypes.c_int),
        ("bit_gravity", ctypes.c_int),
        ("win_gravity", ctypes.c_int),
        ("backing_store", ctypes.c_int),
        ("backing_planes", ctypes.c_ulong),
        ("backing_pixel", ctypes.c_ulong),
        ("save_under", ctypes.c_int),
        ("colormap", ctypes.c_ulong),
        ("map_installed", ctypes.c_int),
        ("map_state", ctypes.c_int),  # 2 == IsViewable
        ("all_event_masks", ctypes.c_long),
        ("your_event_mask", ctypes.c_long),
        ("do_not_propagate_mask", ctypes.c_long),
        ("override_redirect", ctypes.c_int),
        ("screen", ctypes.c_void_p),
    ]


class X11Helper:
    """Minimal libX11 + optional libXtst wrapper via ctypes for window lookup and key injection."""

    def __init__(self, display_name: str | None = None) -> None:
        lib_path = ctypes.util.find_library("X11") or "libX11.so.6"
        self.x11 = ctypes.cdll.LoadLibrary(lib_path)
        self.x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
        self.x11.XOpenDisplay.restype = ctypes.c_void_p
        self.x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
        self.x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
        self.x11.XDefaultRootWindow.restype = ctypes.c_ulong
        self.x11.XQueryTree.argtypes = [
            ctypes.c_void_p,
            ctypes.c_ulong,
            ctypes.POINTER(ctypes.c_ulong),
            ctypes.POINTER(ctypes.c_ulong),
            ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)),
            ctypes.POINTER(ctypes.c_uint),
        ]
        self.x11.XQueryTree.restype = ctypes.c_int
        self.x11.XFree.argtypes = [ctypes.c_void_p]
        self.x11.XFetchName.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(ctypes.c_char_p)]
        self.x11.XFetchName.restype = ctypes.c_int
        self.x11.XInternAtom.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
        self.x11.XInternAtom.restype = ctypes.c_ulong
        self.x11.XGetWindowProperty.argtypes = [
            ctypes.c_void_p,
            ctypes.c_ulong,
            ctypes.c_ulong,
            ctypes.c_long,
            ctypes.c_long,
            ctypes.c_int,
            ctypes.c_ulong,
            ctypes.POINTER(ctypes.c_ulong),
            ctypes.POINTER(ctypes.c_int),
            ctypes.POINTER(ctypes.c_ulong),
            ctypes.POINTER(ctypes.c_ulong),
            ctypes.POINTER(ctypes.c_void_p),
        ]
        self.x11.XGetWindowProperty.restype = ctypes.c_int
        self.x11.XGetWindowAttributes.argtypes = [
            ctypes.c_void_p,
            ctypes.c_ulong,
            ctypes.POINTER(_XWindowAttributes),
        ]
        self.x11.XGetWindowAttributes.restype = ctypes.c_int
        self.x11.XTranslateCoordinates.argtypes = [
            ctypes.c_void_p,
            ctypes.c_ulong,
            ctypes.c_ulong,
            ctypes.c_int,
            ctypes.c_int,
            ctypes.POINTER(ctypes.c_int),
            ctypes.POINTER(ctypes.c_int),
            ctypes.POINTER(ctypes.c_ulong),
        ]
        self.x11.XTranslateCoordinates.restype = ctypes.c_int
        self.x11.XStringToKeysym.argtypes = [ctypes.c_char_p]
        self.x11.XStringToKeysym.restype = ctypes.c_ulong
        self.x11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
        self.x11.XKeysymToKeycode.restype = ctypes.c_ubyte
        self.x11.XFlush.argtypes = [ctypes.c_void_p]

        self.xtst = None
        try:
            xtst_path = ctypes.util.find_library("Xtst") or "libXtst.so.6"
            self.xtst = ctypes.cdll.LoadLibrary(xtst_path)
            self.xtst.XTestFakeKeyEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
            self.xtst.XTestFakeKeyEvent.restype = ctypes.c_int
        except OSError:
            self.xtst = None

        enc = display_name.encode("utf-8") if display_name else None
        self.dpy = self.x11.XOpenDisplay(enc)
        if not self.dpy:
            raise RuntimeError(f"Unable to open X11 display {display_name or os.environ.get('DISPLAY', '')!r}")
        self.root = self.x11.XDefaultRootWindow(self.dpy)
        self.atom_net_wm_name = self.x11.XInternAtom(self.dpy, b"_NET_WM_NAME", 0)
        self.atom_wm_class = self.x11.XInternAtom(self.dpy, b"WM_CLASS", 0)
        self.atom_wm_name = self.x11.XInternAtom(self.dpy, b"WM_NAME", 0)

    def close(self) -> None:
        if self.dpy:
            self.x11.XCloseDisplay(self.dpy)
            self.dpy = None

    def _read_text_prop(self, wid: int, atom: int) -> str:
        actual_type = ctypes.c_ulong(0)
        actual_fmt = ctypes.c_int(0)
        nitems = ctypes.c_ulong(0)
        bytes_after = ctypes.c_ulong(0)
        prop_ptr = ctypes.c_void_p()
        rc = self.x11.XGetWindowProperty(
            self.dpy,
            wid,
            atom,
            0,
            256,
            0,
            0,  # AnyPropertyType
            ctypes.byref(actual_type),
            ctypes.byref(actual_fmt),
            ctypes.byref(nitems),
            ctypes.byref(bytes_after),
            ctypes.byref(prop_ptr),
        )
        if rc != 0 or not prop_ptr.value or nitems.value == 0:
            if prop_ptr.value:
                self.x11.XFree(prop_ptr)
            return ""
        try:
            raw = ctypes.string_at(prop_ptr.value, nitems.value)
            return raw.replace(b"\x00", b" ").decode("utf-8", errors="replace").strip()
        finally:
            self.x11.XFree(prop_ptr)

    def _window_title(self, wid: int) -> str:
        parts: list[str] = []
        for atom in (self.atom_net_wm_name, self.atom_wm_class, self.atom_wm_name):
            val = self._read_text_prop(wid, atom)
            if val:
                parts.append(val)
        if not parts:
            name = ctypes.c_char_p()
            if self.x11.XFetchName(self.dpy, wid, ctypes.byref(name)) and name.value:
                try:
                    parts.append(name.value.decode("utf-8", errors="replace"))
                finally:
                    self.x11.XFree(name)
        return " | ".join(parts)

    def find_window(self, title_substr: str, min_width: int = 320, min_height: int = 200) -> X11WindowInfo | None:
        needle = title_substr.lower()
        matches: list[X11WindowInfo] = []
        stack = [self.root]
        while stack:
            wid = stack.pop()
            root_ret = ctypes.c_ulong()
            parent_ret = ctypes.c_ulong()
            children_ptr = ctypes.POINTER(ctypes.c_ulong)()
            nchildren = ctypes.c_uint(0)
            if not self.x11.XQueryTree(
                self.dpy,
                wid,
                ctypes.byref(root_ret),
                ctypes.byref(parent_ret),
                ctypes.byref(children_ptr),
                ctypes.byref(nchildren),
            ):
                continue
            try:
                for i in range(nchildren.value):
                    child = int(children_ptr[i])
                    stack.append(child)
                    title = self._window_title(child)
                    if not title or needle not in title.lower():
                        continue
                    attrs = _XWindowAttributes()
                    if not self.x11.XGetWindowAttributes(self.dpy, child, ctypes.byref(attrs)):
                        continue
                    if attrs.map_state != 2 or attrs.width < min_width or attrs.height < min_height:
                        continue
                    tx = ctypes.c_int(0)
                    ty = ctypes.c_int(0)
                    child_ret = ctypes.c_ulong(0)
                    self.x11.XTranslateCoordinates(
                        self.dpy, child, self.root, 0, 0, ctypes.byref(tx), ctypes.byref(ty), ctypes.byref(child_ret)
                    )
                    matches.append(
                        X11WindowInfo(
                            wid=child,
                            title=title,
                            x=tx.value,
                            y=ty.value,
                            width=attrs.width,
                            height=attrs.height,
                        )
                    )
            finally:
                if children_ptr:
                    self.x11.XFree(children_ptr)
        if not matches:
            return None
        matches.sort(key=lambda w: w.width * w.height, reverse=True)
        return matches[0]

    def send_key(self, keysym_name: str, hold_s: float = 0.12) -> bool:
        if self.xtst is not None:
            ks = self.x11.XStringToKeysym(keysym_name.encode("ascii"))
            if ks:
                kc = self.x11.XKeysymToKeycode(self.dpy, ks)
                if kc:
                    self.xtst.XTestFakeKeyEvent(self.dpy, kc, 1, 0)
                    self.x11.XFlush(self.dpy)
                    time.sleep(hold_s)
                    self.xtst.XTestFakeKeyEvent(self.dpy, kc, 0, 0)
                    self.x11.XFlush(self.dpy)
                    return True
        if shutil.which("xdotool"):
            subprocess.run(["xdotool", "key", "--delay", str(int(hold_s * 1000)), keysym_name], check=False)
            return True
        return False


def verify_game_sha1(game_exe: pathlib.Path, manifest_path: pathlib.Path) -> str:
    h = hashlib.sha1()
    with game_exe.open("rb") as f:
        while chunk := f.read(1 << 20):
            h.update(chunk)
    digest = h.hexdigest()
    if manifest_path.exists():
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        known = {
            b["sha1"].lower(): b["id"]
            for b in manifest.get("accepted_builds", manifest.get("builds", []))
            if "sha1" in b
        }
        if digest.lower() in known:
            return f"{known[digest.lower()]} ({digest})"
        raise ValueError(
            f"Unrecognized LEGOBatman.exe SHA-1 {digest}; expected one of {list(known.keys())}"
        )
    return digest


def capture_window_to_ppm(
    win: X11WindowInfo,
    out_ppm: pathlib.Path,
    backend: str,
    display: str,
    resize: tuple[int, int] | None = None,
) -> tuple[int, int]:
    """Capture `win` as binary P6 PPM (RGB, maxval=255) compatible with tools/oracle/pixel_gate.py."""
    out_ppm.parent.mkdir(parents=True, exist_ok=True)
    if backend == "import":
        cmd = ["import", "-silent", "-window", hex(win.wid)]
        if resize is not None:
            cmd += ["-resize", f"{resize[0]}x{resize[1]}!"]
        cmd += ["-depth", "8", f"ppm:{out_ppm}"]
        subprocess.run(cmd, check=True, env={**os.environ, "DISPLAY": display})
    elif backend == "ffmpeg":
        cmd = [
            "ffmpeg",
            "-y",
            "-loglevel",
            "error",
            "-f",
            "x11grab",
            "-video_size",
            f"{win.width}x{win.height}",
            "-i",
            f"{display}+{win.x},{win.y}",
            "-frames:v",
            "1",
        ]
        if resize is not None:
            cmd += ["-vf", f"scale={resize[0]}:{resize[1]}"]
        cmd += ["-f", "image2", "-vcodec", "ppm", str(out_ppm)]
        subprocess.run(cmd, check=True)
    else:
        raise ValueError(f"Unknown capture backend: {backend}")

    # Validate P6 PPM header and return dimensions.
    data = out_ppm.read_bytes()
    if not data.startswith(b"P6"):
        raise RuntimeError(f"{out_ppm} is not P6 binary PPM (header={data[:16]!r})")
    idx = 2
    tokens: list[bytes] = []
    while len(tokens) < 3:
        while idx < len(data) and data[idx] in b" \t\r\n":
            idx += 1
        if data[idx] == ord("#"):
            while idx < len(data) and data[idx] != ord("\n"):
                idx += 1
            continue
        start = idx
        while idx < len(data) and data[idx] not in b" \t\r\n#":
            idx += 1
        tokens.append(data[start:idx])
    return int(tokens[0]), int(tokens[1])


def read_ppm_dimensions(path: pathlib.Path) -> tuple[int, int]:
    data = path.read_bytes()[:256]
    idx = 0
    tokens: list[bytes] = []
    while len(tokens) < 4:
        while idx < len(data) and data[idx] in b" \t\r\n":
            idx += 1
        if idx >= len(data):
            raise RuntimeError(f"truncated PPM header: {path}")
        if data[idx] == ord("#"):
            while idx < len(data) and data[idx] != ord("\n"):
                idx += 1
            continue
        start = idx
        while idx < len(data) and data[idx] not in b" \t\r\n#":
            idx += 1
        tokens.append(data[start:idx])
    if tokens[0] != b"P6" or tokens[3] != b"255":
        raise RuntimeError(f"invalid P6 PPM header: {path}")
    return int(tokens[1]), int(tokens[2])


def save_png_preview(ppm_path: pathlib.Path) -> pathlib.Path | None:
    png_path = ppm_path.with_suffix(".png")
    try:
        from PIL import Image

        with Image.open(ppm_path) as im:
            im.save(png_path)
        return png_path
    except Exception:
        if shutil.which("ffmpeg"):
            subprocess.run(
                ["ffmpeg", "-y", "-loglevel", "error", "-i", str(ppm_path), str(png_path)],
                check=False,
            )
            return png_path if png_path.exists() else None
    return None


def parse_schedule(raw: str) -> list[tuple[str, float]]:
    items: list[tuple[str, float]] = []
    for part in raw.split(","):
        part = part.strip()
        if not part:
            continue
        if ":" not in part:
            raise ValueError(f"Invalid schedule entry {part!r}; expected NAME:SECONDS (e.g. S-01:6)")
        name, sec_s = part.split(":", 1)
        items.append((name.strip(), float(sec_s)))
    items.sort(key=lambda x: x[1])
    return items


def parse_auto_keys(raw: str) -> list[tuple[float, str]]:
    items: list[tuple[float, str]] = []
    for part in raw.split(","):
        part = part.strip()
        if not part:
            continue
        if ":" not in part:
            raise ValueError(f"Invalid --auto-keys entry {part!r}; expected SECONDS:KEYSYM (e.g. 14:Return)")
        sec_s, key = part.split(":", 1)
        items.append((float(sec_s), key.strip()))
    items.sort(key=lambda x: x[0])
    return items


def parse_resize(raw: str | None) -> tuple[int, int] | None:
    if not raw:
        return None
    if "x" not in raw.lower():
        raise ValueError(f"Invalid --resize {raw!r}; expected WxH (e.g. 1920x1080)")
    w_s, h_s = raw.lower().split("x", 1)
    return int(w_s), int(h_s)


def resolve_runner(mode: str, wine_path: pathlib.Path, proton_path: pathlib.Path) -> tuple[str, pathlib.Path]:
    if mode == "proton":
        if not proton_path.is_file():
            raise FileNotFoundError(f"Proton launcher not found: {proton_path}")
        return "proton", proton_path
    if mode == "wine":
        if wine_path.is_file():
            return "wine", wine_path
        found = shutil.which(str(wine_path)) or shutil.which("wine")
        if found:
            return "wine", pathlib.Path(found)
        raise FileNotFoundError(f"Wine binary not found: {wine_path}")
    # auto: prefer GE-Proton launcher when present because it provisions DXVK & DirectX DLLs automatically.
    if proton_path.is_file():
        return "proton", proton_path
    if wine_path.is_file():
        return "wine", wine_path
    found = shutil.which("wine")
    if found:
        return "wine", pathlib.Path(found)
    raise FileNotFoundError(f"Neither {wine_path}, {proton_path}, nor system 'wine' was found")


def resolve_capture_backend(requested: str) -> str:
    if requested != "auto":
        if not shutil.which(requested):
            raise FileNotFoundError(f"Capture backend {requested!r} is not installed")
        return requested
    for cand in ("import", "ffmpeg"):
        if shutil.which(cand):
            return cand
    raise FileNotFoundError("Neither ImageMagick 'import' nor 'ffmpeg' was found on PATH")


def init_prefix_if_needed(
    runner_kind: str,
    runner_path: pathlib.Path,
    prefix: pathlib.Path,
    env: dict[str, str],
) -> None:
    prefix.mkdir(parents=True, exist_ok=True)
    if runner_kind == "wine":
        if (prefix / "system.reg").exists():
            return
        print(f"[capture-wine] Initializing new Wine prefix at {prefix} ...")
        wineboot = runner_path.parent / "wineboot"
        cmd = [str(wineboot), "-u"] if wineboot.is_file() else [str(runner_path), "wineboot", "-u"]
        subprocess.run(cmd, env=env, check=True)
    else:
        (prefix / "pfx").mkdir(parents=True, exist_ok=True)


def write_windowed_pcconfig(
    runner_kind: str,
    prefix: pathlib.Path,
    width: int,
    height: int,
) -> pathlib.Path:
    """Pre-seed LEGO Batman's pcconfig.txt inside the prefix so captures use deterministic dimensions."""
    pfx_root = (prefix / "pfx") if runner_kind == "proton" else prefix
    user_name = "steamuser" if runner_kind == "proton" else os.environ.get("USER", "steamuser")
    cfg_dir = (
        pfx_root
        / "drive_c/users"
        / user_name
        / "AppData/Local/Warner Bros. Interactive Entertainment/LEGO Batman"
    )
    cfg_dir.mkdir(parents=True, exist_ok=True)
    cfg_path = cfg_dir / "pcconfig.txt"
    cfg_path.write_text(
        f"FileVersion                 6\n"
        f"ScreenWidth                 {width}\n"
        f"ScreenHeight                {height}\n"
        f"WindowWidth                 {width}\n"
        f"WindowHeight                {height}\n"
        f"WindowLeft                  0\n"
        f"WindowTop                   0\n"
        f"ScreenRefreshRate           60\n"
        f"VerticalSync                1\n"
        f"AspectRatio                 2\n"
        f"EnhanceGraphics             1\n"
        f"ScreenBlur                  1\n"
        f"EdgeAA                      0\n"
        f"ShaderQuality               1\n"
        f"ShadowQuality               2\n"
        f"WaterQuality                2\n"
        f"TextureQuality              2\n"
        f"Windowed                    1\n",
        encoding="ascii",
    )
    return cfg_path


def kill_wineserver(runner_kind: str, runner_path: pathlib.Path, prefix: pathlib.Path, env: dict[str, str]) -> None:
    ws_env = env.copy()
    if runner_kind == "wine":
        ws = runner_path.parent / "wineserver"
        ws_env["WINEPREFIX"] = str(prefix)
    else:
        ws = runner_path.parent / "files/bin/wineserver"
        ws_env["WINEPREFIX"] = str(prefix / "pfx")
    if ws.is_file():
        subprocess.run([str(ws), "-k"], env=ws_env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Launch retail LEGOBatman.exe under Wine/GE-Proton and capture *.oracle.ppm reference frames."
    )
    parser.add_argument("--mode", choices=["auto", "wine", "proton"], default="auto", help="Runner mode")
    parser.add_argument("--wine", type=pathlib.Path, default=DEFAULT_WINE, help="Path to Wine binary")
    parser.add_argument("--proton", type=pathlib.Path, default=DEFAULT_PROTON, help="Path to GE-Proton launcher")
    parser.add_argument("--prefix", type=pathlib.Path, default=DEFAULT_PREFIX, help="Wine/Proton prefix directory (auto-created)")
    parser.add_argument("--game", type=pathlib.Path, default=DEFAULT_GAME, help="Path to retail LEGOBatman.exe")
    parser.add_argument("--manifest", type=pathlib.Path, default=DEFAULT_MANIFEST, help="binary-manifest.json path")
    parser.add_argument("--out-dir", type=pathlib.Path, default=DEFAULT_OUT_DIR, help="Output directory for *.oracle.ppm")
    parser.add_argument("--backend", choices=["auto", "import", "ffmpeg", "d3d9"], default="auto", help="D3D9 backbuffer or X11 capture backend")
    parser.add_argument("--window-title", default="LEGO", help="Substring to match the game's X11 window title")
    parser.add_argument("--window-timeout", type=float, default=45.0, help="Seconds to wait for game window")
    parser.add_argument("--schedule", default="", help="Comma-separated NAME:SECONDS captures (e.g. S-01:5,S-02:11,S-03:18)")
    parser.add_argument("--interval", type=float, default=3.0, help="Seconds between captures if --schedule is omitted")
    parser.add_argument("--count", type=int, default=3, help="Number of captures if --schedule is omitted")
    parser.add_argument("--auto-keys", default="", help="Comma-separated SECONDS:KEYSYM (e.g. 16:Return,22:Return)")
    parser.add_argument("--width", type=int, default=1920, help="Pre-seeded pcconfig.txt window width")
    parser.add_argument("--height", type=int, default=1080, help="Pre-seeded pcconfig.txt window height")
    parser.add_argument("--resize", default=None, help="Optional output WxH resize (e.g. 1920x1080)")
    parser.add_argument("--fps-cap", type=int, default=60, help="DXVK d3d9.maxFrameRate cap (default: 60)")
    parser.add_argument("--save-png", action="store_true", help="Also save .png previews beside each .oracle.ppm")
    parser.add_argument("--skip-pcconfig", action="store_true", help="Do not overwrite pcconfig.txt inside prefix")
    parser.add_argument("--dry-run", action="store_true", help="Validate environment & print command without launching")
    args = parser.parse_args()

    game_exe = args.game.expanduser().resolve()
    prefix = args.prefix.expanduser().resolve()
    out_dir = args.out_dir.expanduser().resolve()
    display = os.environ.get("DISPLAY", ":0")

    if not game_exe.is_file():
        print(f"ERROR: retail binary not found: {game_exe}", file=sys.stderr)
        return 2

    build_desc = verify_game_sha1(game_exe, args.manifest)
    runner_kind, runner_path = resolve_runner(args.mode, args.wine.expanduser(), args.proton.expanduser())
    backend = args.backend if args.backend == "d3d9" else resolve_capture_backend(args.backend)
    resize = parse_resize(args.resize)

    if args.schedule:
        schedule = parse_schedule(args.schedule)
    else:
        schedule = [(f"S-{i + 1:02d}", (i + 1) * args.interval) for i in range(args.count)]
    auto_keys = parse_auto_keys(args.auto_keys) if args.auto_keys else []

    env = os.environ.copy()
    env["DISPLAY"] = display
    env["WINEDEBUG"] = env.get("WINEDEBUG", "-all")
    env["DXVK_CONFIG"] = f"d3d9.maxFrameRate = {args.fps_cap}"
    env["DXVK_HUD"] = "0"
    env["PROTON_ENABLE_WAYLAND"] = "0"
    if runner_kind == "wine":
        env["WINEPREFIX"] = str(prefix)
        env["WINEARCH"] = env.get("WINEARCH", "win64")
        launch_cmd = [str(runner_path), str(game_exe)]
    else:
        env["STEAM_COMPAT_DATA_PATH"] = str(prefix)
        env["STEAM_COMPAT_CLIENT_INSTALL_PATH"] = str(runner_path.parent)
        launch_cmd = [str(runner_path), "run", str(game_exe)]

    print(f"[capture-wine] Retail binary : {game_exe} [{build_desc}]")
    print(f"[capture-wine] Runner        : {runner_kind} -> {runner_path}")
    print(f"[capture-wine] Prefix        : {prefix}")
    print(f"[capture-wine] Output dir    : {out_dir}")
    print(f"[capture-wine] Capture tool  : {backend} (DISPLAY={display})")
    print(f"[capture-wine] Schedule      : {schedule}")
    if auto_keys:
        print(f"[capture-wine] Auto keys     : {auto_keys}")

    if args.dry_run:
        print(f"[capture-wine] Dry-run cmd   : {' '.join(launch_cmd)}")
        return 0

    init_prefix_if_needed(runner_kind, runner_path, prefix, env)
    if not args.skip_pcconfig:
        cfg = write_windowed_pcconfig(runner_kind, prefix, args.width, args.height)
        print(f"[capture-wine] Seeded config : {cfg} ({args.width}x{args.height} windowed)")

    out_dir.mkdir(parents=True, exist_ok=True)
    if backend == "d3d9":
        if runner_kind != "proton":
            raise RuntimeError("D3D9 interception currently requires GE-Proton so the real DXVK DLL can be resolved safely")
        if resize is not None:
            raise RuntimeError("--resize is not supported by the D3D9 backbuffer backend; set --width/--height instead")
        real_d3d9 = runner_path.parent / "files/lib/wine/dxvk/i386-windows/d3d9.dll"
        if not real_d3d9.is_file():
            raise FileNotFoundError(f"32-bit DXVK D3D9 DLL not found: {real_d3d9}")
        proxy = ROOT / "build/generated/d3d9_capture_proxy.dll"
        subprocess.run([sys.executable, str(ROOT / "tools/oracle/build_d3d9_capture_proxy.py"), "--out", str(proxy)], check=True)
        wow_dir = prefix / "pfx/drive_c/windows/syswow64"
        wow_dir.mkdir(parents=True, exist_ok=True)
        shutil.copy2(proxy, wow_dir / "d3d9.dll")
        env["WINEDLLOVERRIDES"] = "d3d9=n,b"
        env["BAT_BRICKS_REAL_D3D9"] = "Z:" + str(real_d3d9).replace("/", "\\")
        env["BAT_BRICKS_CAPTURE_DIR"] = "Z:" + str(out_dir).replace("/", "\\")
        env["BAT_BRICKS_CAPTURE_SCHEDULE"] = ",".join(f"{name}:{seconds:g}" for name, seconds in schedule)
        print(f"[capture-wine] D3D9 proxy   : {wow_dir / 'd3d9.dll'} -> {real_d3d9}")
        # Proton refreshes its DXVK DLLs at every launch and overwrites app-local
        # prefix copies. Launch with GE-Proton's own Wine binary after prefix setup
        # so the capture proxy remains installed and forwards to the real DXVK DLL.
        wine_bin = runner_path.parent / "files/bin/wine"
        if not wine_bin.is_file():
            raise FileNotFoundError(f"GE-Proton Wine binary not found: {wine_bin}")
        runner_kind = "wine"
        runner_path = wine_bin
        env["WINEPREFIX"] = str(prefix / "pfx")
        env["WINEARCH"] = "win64"
        launch_cmd = [str(wine_bin), str(game_exe)]
    x11 = X11Helper(display)
    if backend == "d3d9":
        for scene, _ in schedule:
            stale_frame = (out_dir / f"{scene}.oracle.ppm").resolve()
            if stale_frame.parent != out_dir:
                x11.close()
                raise ValueError(f"D3D9 capture name must be a filename, got {scene!r}")
            stale_frame.unlink(missing_ok=True)
    proc: subprocess.Popen[bytes] | None = None
    captured: list[pathlib.Path] = []
    try:
        print(f"[capture-wine] Launching {game_exe.name} ...")
        proc = subprocess.Popen(launch_cmd, cwd=str(game_exe.parent), env=env)

        deadline = time.monotonic() + args.window_timeout
        win: X11WindowInfo | None = None
        while time.monotonic() < deadline:
            win = x11.find_window(args.window_title)
            if win is not None:
                break
            if proc.poll() is not None and proc.returncode != 0:
                raise RuntimeError(f"Game exited prematurely with code {proc.returncode} before window appeared")
            time.sleep(0.25)

        if win is None:
            raise TimeoutError(
                f"Timed out after {args.window_timeout:.1f}s waiting for X11 window matching {args.window_title!r}"
            )

        t0 = time.monotonic()
        print(
            f"[capture-wine] Found window {hex(win.wid)} '{win.title}' "
            f"({win.width}x{win.height} @ {win.x},{win.y})"
        )

        # Merge capture and auto-key events chronologically.
        timeline: list[tuple[float, str, str]] = []
        for scene, ts in schedule:
            timeline.append((ts, "capture", scene))
        for ts, key in auto_keys:
            timeline.append((ts, "key", key))
        timeline.sort(key=lambda item: item[0])

        for ts, kind, payload in timeline:
            while True:
                remaining = ts - (time.monotonic() - t0)
                if remaining <= 0:
                    break
                if proc.poll() is not None and proc.returncode != 0:
                    raise RuntimeError(f"Game exited early (code={proc.returncode}) at t={time.monotonic() - t0:.1f}s")
                time.sleep(min(remaining, 0.1))

            if kind == "key":
                ok = x11.send_key(payload)
                print(f"[capture-wine] t={ts:5.1f}s key '{payload}' sent={ok}")
                continue

            # Refresh geometry in case the game resized/mode-switched after initial window creation.
            cur_win = x11.find_window(args.window_title) or win
            out_ppm = out_dir / f"{payload}.oracle.ppm"
            if backend == "d3d9":
                deadline_capture = time.monotonic() + 30.0
                while time.monotonic() < deadline_capture and not out_ppm.is_file():
                    if proc.poll() is not None:
                        break
                    time.sleep(0.05)
                if not out_ppm.is_file():
                    raise RuntimeError(f"D3D9 Present hook did not write {out_ppm.name}; check proxy load and schedule")
                cw, ch = read_ppm_dimensions(out_ppm)
            else:
                cw, ch = capture_window_to_ppm(cur_win, out_ppm, backend, display, resize)
            captured.append(out_ppm)
            msg = f"[capture-wine] t={ts:5.1f}s captured {out_ppm.name} ({cw}x{ch})"
            if args.save_png:
                png = save_png_preview(out_ppm)
                if png:
                    msg += f" + {png.name}"
            print(msg)

        print(f"PASS: Captured {len(captured)} reference frame(s) in {out_dir}")
        print(
            f"Next: python3 tools/oracle/pixel_gate.py --ref-dir {out_dir} "
            f"--cand-dir <candidate_dir> --max-delta 1 --max-bad-pct 0.05"
        )
        return 0
    finally:
        x11.close()
        if proc is not None and proc.poll() is None:
            proc.send_signal(signal.SIGTERM)
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
        kill_wineserver(runner_kind, runner_path, prefix, env)


if __name__ == "__main__":
    raise SystemExit(main())
