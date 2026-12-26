# bat-bricks TODO

This is an index of outstanding work, not a second execution queue. `docs/QUEUE.md` is authoritative; items below summarize known project-wide work and should be moved or updated there before implementation.

## Port completion

- [ ] Finish M4 NuArena/NuPtr32 integration in lb1 heap and file loaders; validate 32-bit versus 64-bit lockstep.
- [ ] Build and run the Android debug APK; verify Vulkan boot, lifecycle, input, and rendering on device.
- [ ] Advance beyond the current Linux opening/menu/cutscene path and record gameplay, level, save, audio, video, and input coverage.
- [ ] Resolve and track runtime traps and unimplemented APIs; do not treat successful linking or rendering as full compatibility.
- [ ] Add reference captures for representative scenes and report parity separately from deterministic self-comparison.

## M5 user-facing options

- [ ] Keep original rendering and behavior as the default baseline.
- [ ] Add resolution scaling, Hor+ widescreen, touch overlay, Nintendo button layout, FPS display, and cutscene skipping behind individually configurable options.
- [ ] Define preset semantics only after technical feasibility and baseline behavior are documented.

## Enhanced Rendering Framework research

- [ ] Complete the evidence-based audit and architecture proposal in `docs/ERF_DESIGN.md` before implementing any rendering enhancement.
- [ ] Map NuCore rendering, D3D9/D3DX9, shaders, buffers, textures, materials, lighting, render states, depth/stencil, render targets, cameras, scene transforms, animation, transparency, particles, UI/HUD, shadows, and post-processing.
- [ ] Compare Vulkan, WebGPU/Dawn, OpenGL, D3D12, and Metal against actual project platforms and toolchains.
- [ ] Assess temporal rendering and object tracking requirements, including UI exclusion, cuts, transparency, disocclusion, history invalidation, and presentation latency.
- [ ] Assess AO, directional shadows, rim lighting, geometry changes, AA, screen-space effects, post-processing, and environmental effects for fidelity, dependencies, cost, and risk.
- [ ] Propose independently configurable modes, sample configuration, hardware tiers, reproducible benchmarks, visual validation, risks, and a dependency-ordered roadmap.
- [ ] Do not implement ERF features or edit the decompiled game as part of this research task.
