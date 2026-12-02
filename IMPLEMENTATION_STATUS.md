# PAL 0.1.0 implementation status

The repository began with six architecture documents and no implementation. All six were read before implementation started. The source tree now contains the five static library targets, private adapters, five examples, tests, package exports and documentation. All roadmap phases and the local distribution audit are complete.

## Roadmap and acceptance evidence

| Phase | Delivered | Verification |
|---|---|---|
| 0 · Build spike | Xmake 3.1.2, SHA-256-pinned SDL 3.4.18 and Filament 1.81.0. Matching host matc, static library and native XID bridge. | Built Xmake locally, compiled a material, linked the Filament SDK, submitted a native OpenGL frame and tore down the engine before the window. Built pinned SDL from source into a private prefix. |
| 1 · Core and headless | C++23 expected-based errors, timing, math, logging, file buffers and single-use App. | The ten-update example, lifecycle and math tests pass. Starting twice and updating outside the running state return errors. Failed startup releases retained state. Independent Apps, repeated stop and GraphicsAPI::None are covered. An isolated GCC build runs without a display or vendor SDKs. |
| 2 · Scene | Shared registry, weak generational entities, arbitrary movable components, queries, command buffer, hierarchy and active camera. | Unit tests cover shared ownership, registry expiration, stale reuse, cross-scene parenting, cycles, nested transforms, preserve-world success and failure, parented world aim, rejected traversal edits and deferred removal. |
| 3 · Platform | Independent SDL Window, input snapshots, ordered owned events, logical and pixel sizes and borrowed native surfaces. | Injected keyboard, UTF-8 and close events test transient resets, held state and close policy. Two-window routing, native resize/minimize/restore, borrowed-window survival and failed renderer startup are exercised. A borrowed 2× density window fixture verifies framebuffer units and skipped minimized frames. |
| 4 · Filament | Device-local scene mirrors, resources and primitives, cameras, unlit/PBR materials, three light types, target management and explicit backend selection. | Tests read actual pixels for a clear, gray plane, custom geometry, lit geometry and stale resources. Changing viewport width checks automatic and fixed aspect numerically. Independent engines render a shared scene and reject foreign resources. Frame tests inject a skipped begin, an end failure and device loss. |
| 5 · Packaging | Relocatable CMake component exports, offline Xmake recipe, feature/ABI manifest, notices, examples, guides and Linux/Windows CI. | Clean external applications use installed headers and archives through both build systems. The desktop consumer reads the default material's pixels. A separate CMake executable imports just scene with SDL discovery disabled. Headless consumers inspect symbols and dynamic dependencies. |
| 6 · Extensions | Asynchronous offscreen capture, local glTF and GLB loading, per-placement instancing, multiple views, multiple windows and post-MVP module proposals. | Color and position checks cover an external percent-encoded buffer, a GLB, two instances, two adjacent viewports, top-to-bottom image rows, resource replacement/release and multiple targets. Two native swapchains submit on one device and detach before window destruction. |

## Architecture audit

| Specification | Implementation and evidence |
|---|---|
| README.md | Applications define every main and own their loops. The library sources contain no gameplay loop, sleep or frame cap. CPU-only builds exclude both vendor adapters. The portable headers are independently includable without vendor headers. |
| 01-architecture.md | Xmake target dependencies follow the specified direction. App owns services and tears down its renderer before owned windows. Scene and renderer use distinct generation scopes. The API guide documents owner-thread and borrowing rules. |
| 02-api.md | Public headers and the basic, manual-loop and headless examples implement the proposed calling conventions. Unit and integration tests cover lifecycle, selection, coordinates, component queries, error returns and timing. |
| 03-rendering.md | The sole GPU adapter is Filament. Checked-in materials compile with the SDK's matc. Mesh and texture upload callbacks own their buffers. Per-view mirrors reconcile deletion, visibility and component changes. Pixel tests cover actual draws and composition. |
| 04-build.md | Xmake builds the source and installs headers, static archives, embedded materials, metadata and licenses. Compiler/runtime and vendor versions accompany each variant. The CI matrix archives and checksums SDKs after testing the installed consumers. |
| 05-implementation.md | All seven phases have implementations. The table above maps acceptance tests to the phase that exercises them. The guides cover getting started, public API, ownership, timing, graphics compatibility, asset workflow, packaging and troubleshooting. |

## Decisions and boundaries

- The local Xmake repository replaces the proposal's illustrative public URL. Built-in material packages are embedded. SDL is a shared external dependency for SDKs that enable windows.
- Linux graphics uses the upstream x86-64 Clang/libc++ ABI. CPU-only builds use the native C++23 toolchain. Windows SDK packaging distinguishes MD and MDd libraries and uses the archive layout of the actual Windows release.
- Auto selects OpenGL. A requested unavailable backend returns an error. GLX needs an X11 display for offscreen rendering. Vulkan offscreen readback was also exercised with DISPLAY and WAYLAND_DISPLAY unset.
- Desktop gltfio 1.81 needs the source filename for external geometry. PAL supplies this alongside image buffers. One-shot GL readback queues driver completion with zero caller wait so the application can get its pixels without submitting a later frame.
- Architecture choices, MIT licensing and separate optional module proposals are recorded in [decisions.md](docs/decisions.md).

## Host validation

Linux x86-64 on Arch, GCC 16.2.1/libstdc++ and Clang 23.1.4/libc++. The host tests use XWayland and isolated Xvfb. Rendering was exercised on the RX 6600 with Mesa OpenGL/radeonsi and Vulkan/RADV, and in software with llvmpipe and lavapipe.

- Debug and release headless builds ran from a separate source tree with no Filament or SDL SDK and no display. The executable depends only on the C, C++, compiler and math runtimes. Library and consumer symbol checks cover the absence of main and vendor references.
- Desktop tests run with both system and project-local pinned SDL. The hardware and software backends render on a window and offscreen. All five examples ran. The three interactive examples received WM_DELETE_WINDOW on a private display and exited successfully.
- Combined AddressSanitizer and UndefinedBehaviorSanitizer builds instrumented PAL and the tests on Linux. Tests include headless startup/shutdown, native windows, pending upload/readback ownership, glTF placement and release. Vendor libraries use their shipped build flags.
- Windows x64 headless tests were compiled with MinGW, linked and executed under Wine. PE imports contained only the Windows kernel and C runtime. The Win32 SDL integration test also linked against the official SDL 3.4.18 DLL and passed under Wine. The Win32 SDL and Filament adapter sources generated x64 COFF objects. Windows SDK archive layouts and the host matc version were checked. Native Windows/MSVC linking and graphics execution require a Windows runner.
- The Actions workflow was checked locally with actionlint. Hosted CI has not run from this workspace. Native macOS/Metal and native Wayland rendering have no support claim.
- Reproduction commands and SDK/driver requirements are in [build.md](docs/build.md). Local validation logs are under .deps/audit.

## Final distribution checks

| Installed Linux SDK | Xmake tests | External verification |
|---|---:|---|
| Desktop, debug and release | 6/6 in each mode | CMake and Xmake applications rendered and read back the installed default material |
| Dependency-free headless, debug and release | 3/3 in each mode | CMake and Xmake applications ran without a display. Dependency and main-symbol checks passed |
| SDL-only, release | 4/4 | Both consumers linked and ran |
| Renderer-only, release | 4/4 | Both consumers linked and rendered without SDL |

The final graphics sanitizer build passed all six tests, including destruction with an outstanding readback and a pending vertex upload. It also passed explicit OpenGL and Vulkan hardware runs. Each distributed SDK passed a checkout-path scan. Its public headers match the source installation headers. Every archived file was compared byte-for-byte by SHA-256 with its tested installation, and all six archive checksums passed. The extracted desktop release archive was consumed again through CMake and Xmake. See [SHA256SUMS](dist/SHA256SUMS).

## Next action and verification limits

No local implementation tasks or blockers remain. The next platform qualification step is to execute the checked-in workflow on native Windows before making a Windows desktop compatibility claim. The workflow publishes CI artifacts after its gates pass. The six local Linux archives are available under dist.
