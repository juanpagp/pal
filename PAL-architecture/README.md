# PAL — Portable Applications Library
Architecture specification • proposed v0.1 • implementation handoff

PAL is a C++23, library-first, game-oriented application framework. It supplies portable services and optional scene/rendering abstractions, not an engine-owned runtime. Applications own main(), scheduling, gameplay, and policy. No editor, scripting runtime, mandatory physics, or mandatory scene is required.

Read in order:
- [Architecture](01-architecture.md): boundaries, dependencies and invariants.
- [Public API](02-api.md): proposed contracts and examples.
- [Rendering](03-rendering.md): Filament integration and assets.
- [Build and distribution](04-build.md): Cargo-like workflow and packaging.
- [Implementation plan](05-implementation.md): milestones and acceptance tests.

All APIs are proposed, not implemented. Build snippets are target contracts, not verified working recipes. The agent must validate upstream dependency versions, platform integration and compiler support before locking them. Decisions: C++23, SDL3, Filament, xmake, static library first, scene-owned entities, explicit errors. These are architectural defaults, not user-mandated choices except Filament and user-owned loop.

## Non-negotiable rules
1. Never define main or silently run a loop, sleep, cap frame rate, or schedule gameplay.
2. Core/headless builds must not link SDL or Filament or initialize graphics.
3. No public header exposes vendor types except separately included interop headers.
4. No raw owning pointers in normal user APIs. No global application singleton.
5. No mandatory scene: window-only, offscreen, headless and custom rendering are first-class.
6. Prefer tested small vertical slices over generating speculative subsystems.
