# 05 — Agent implementation plan

## Instructions to implementing agent
Treat this bundle as design intent, not existing code. First inspect repository and available toolchains. Produce ADRs for deviations; do not silently replace Filament or take ownership of main. Verify upstream APIs against pinned source. Implement and test each milestone before expanding scope. Keep public examples compiling. Report unsupported platform/backend combinations explicitly. Do not claim tests passed unless executed.

| Phase | Deliverable | Exit criteria |
|---|---|---|
| 0 | Dependency/build spike | xmake builds minimal library; pinned SDL3/Filament link; host matc works; native surface proof on initial OS |
| 1 | Core/headless | external executable links PAL; user-owned loop; clock/errors/math; no graphics deps |
| 2 | Scene | entity generations, custom components, hierarchy, camera selection; deterministic tests |
| 3 | Platform | SDL window, event queue, input, resize, close, borrowed surface contract |
| 4 | Filament vertical slice | camera + plane visible; clear-only frame; resource cleanup; backend selection |
| 5 | Packaging | installed xmake and CMake consumers, feature variants, examples, docs |
| 6 | Extensions | offscreen readback, glTF, multiple views/windows, optional modules as separate proposals |

Phase 0 is a feasibility spike, not a full implementation. Initial release target Linux/Windows; macOS support only after verification. Offscreen API is architectural requirement but full support may land after MVP; mark unsupported configurations clearly. Audio, physics, UI, networking, jobs, asset hot reload and editor integration are post-MVP. No scripting/editor/physics dependency in core. Optional modules must be independently callable and explicitly stepped by user. Suggested future libraries may be evaluated separately (miniaudio, Jolt, Dear ImGui); no commitments.

## Acceptance tests
- Compile minimal sample and manual loop; verify no PAL main symbol or hidden gameplay loop.
- Headless App starts, ticks N times, stops, no SDL/Filament dependencies or GPU initialization.
- Start failure rolls back; repeated stop harmless; update outside running state errors; close event does not exit process.
- Scene retained after original handle goes out of scope; stale entity rejected after destroy/reuse; cross-scene parenting rejected; cycles rejected; hierarchy world transforms correct; custom component query works; mutation during query rejected.
- Camera looks toward origin; primitive plane visible in rendered smoke test; default material available from installed package; resize updates aspect; minimized frame skipped; beginFrame false does not call endFrame.
- Input held persists across polls, pressed/released reset, multiple events retained, text input correct, high-DPI framebuffer size distinct.
- Explicit unsupported backend returns descriptive error; no silent fallback; no scene and no renderer paths valid.
- Resource release invalidates handles; deferred destruction and upload buffers safe; shutdown clean under ASan/UBSan where supported.
- Borrowed window survives App stop; native surface detached before host destroys it; multiple headless Apps independent.
- External clean project builds against installed PAL via xmake and CMake; no source checkout paths; debug/release variants tested.

## Required documentation from implementation
Getting started, API reference, ownership/threading guide, frame timing guide, backend compatibility matrix, asset/material workflow, build/package guide, troubleshooting, license notices. Document any API differences from this proposal with rationale. Use Doxygen or equivalent for public headers, Markdown tutorials. Maintain examples as executable documentation.

## Definition of done
A developer can install/build PAL, write main.cpp, link against PAL, create a scene and camera, render a plane, process input, and choose their own loop; a second developer can use the same framework headless without graphics dependencies. The repository is reproducible and tested, with known limitations stated. Everything beyond that is incremental, not a prerequisite for first release.
