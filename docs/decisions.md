# Implementation decisions for 0.1

| Decision | Rationale and consequence |
|---|---|
| Distribute static component archives and an installed local Xmake recipe | The architecture's public package URL was illustrative. An installed prefix works offline and can move independently of a source checkout. CMake imports the same archives. |
| Pin SDL 3.4.18 and Filament 1.81.0 | Upstream archives provide a matching matc and prebuilt gltfio materials. The checksum manifest distinguishes Linux and Windows layouts. Linux desktop uses Clang/libc++. Windows selects MSVC MD or MDd. SDL stays an external shared library. |
| Embed both desktop shader variants | The default material travels with the library and has no runtime file lookup. An OpenGL-only configuration can still use the same precompiled materials. |
| Use X11/XWayland and Win32 native tokens | Filament consumes a native XID or HWND, owned by the host or SDL. SurfaceAccess is available through an opt-in header. Native Wayland and Metal need separate platform validation. |
| Use a readable Filament headless swapchain for GPU offscreen targets | This supports the same submission and readback paths as window targets. Service-free Apps and dependency-free builds use the CPU lifecycle. |
| Use a shared CPU registry with generation-checked weak entities | Copying a Scene retains it. Query guards allow mutable component values and defer structural edits. A deep clone of arbitrary user components would require an explicit copying policy. |
| Keep device-local mirrors per submitted view | Consecutive views can show independent cameras and scenes. Updating each mirror before submission prioritizes correctness with mutable public transforms. Post-processing is disabled for the initial linear color/readback path. |
| Provide readbackViews and checked pollCallbacks | A caller can capture a composed target and handle terminal asynchronous device errors within its own loop. |
| Choose MIT for PAL source and include upstream notices | The specification requested a license file and supplied no license text. The distributed SDK retains the dependencies' respective terms. |

## Separate post-MVP proposals

Each future module would have its own target, dependencies, owning service and standalone tests. Adoption would be explicit at the application call site.

| Candidate | Proposed user-controlled boundary |
|---|---|
| Audio | Create a device and submit sounds or listener changes. Evaluate miniaudio separately. |
| Physics | Create a world, step a caller-selected interval and copy selected body transforms into the scene. Evaluate Jolt separately. |
| UI | Feed an input snapshot, construct a UI frame and explicitly submit it. Evaluate Dear ImGui separately. |
| Jobs | Own an executor, submit application jobs and collect results before owner-thread submissions. |
| Networking | Own connections and poll incoming messages at a chosen point in the loop. |
| Hot reload | Poll asset changes, build replacements and swap valid resource handles on the device thread. |
| Editor | Compose independent windows, views and application-owned editing commands over the public APIs. |

The San Miguel showcase explicitly adds static OBJ/MTL import and optional sky/IBL to the v0.1 scope. OBJ geometry and materials use the existing gltfio instancing and lifetime management path. Environment maps are per renderer. The application supplies the paths and lighting, so a newly constructed device still renders the original clear-only or unlit scene.
