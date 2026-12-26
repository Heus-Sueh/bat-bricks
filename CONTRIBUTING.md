# Contributing to bat-bricks

Thanks for helping with the native port. The project is not yet a complete or fully playable game: the Linux renderer has reached live frame presentation, but gameplay coverage, 64-bit lockstep, Android runtime validation, and the remaining milestone gates are still in progress. Rendering a frame does not mean the game is 100% working.

## Before changing code

1. Read `AGENTS.md`, `docs/STATUS.md`, `docs/QUEUE.md`, and `docs/binary-manifest.json`.
2. Work on the first unchecked item in `docs/QUEUE.md`. Put unrelated findings in `docs/PARKING.md`.
3. Keep `third_party/lb1/` and `build/generated/` read-only. Compatibility changes belong in deterministic, anchor-checked tools and port code.
4. Keep platform conditionals inside `src/port/`. Do not add host time or randomness to simulation.
5. Never commit retail executables, libraries, archives, audio, video, extracted game files, or generated bridge output. Verify supplied retail files in place with `tools/verify_assets.py`.

## Changes and evidence

- Preserve the original game behavior as the default. Optional features need explicit opt-in settings and a verified baseline when disabled.
- Add differential checks only when they compare against independent oracle data or the pinned reference.
- Record measured outcomes and remaining blockers in `docs/STATUS.md`; keep it within 120 lines.
- Update `docs/REVERSE_ENGINEERING.md` for unresolved behavior, traps, or compatibility findings.
- Keep documentation clear about what has been demonstrated and what remains unverified.

## Before committing

Run `make check` from a cleanly configured working tree. It builds the Linux x86-32 and x86_64 targets, builds Android arm64, runs unit and differential checks, and checks for drift. Include the observed results in the change description. Do not claim runtime support based only on a successful compile.

Commits should describe one coherent change. Do not push, tag, or publish a release unless the repository owner requests it.

## Pull requests

Describe the queue item addressed, the files and behavior changed, the exact verification commands and results, and any known limitations. For visual changes, attach or link captures from the tested build and identify the platform, renderer, resolution, and scenario.
