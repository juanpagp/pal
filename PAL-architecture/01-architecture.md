# 01 — Architecture

## Dependency graph
```mermaid
graph TD
 User --> App
 User --> Core
 App --> Scene
 App --> PlatformAPI
 App --> RenderAPI
 Scene --> Core
 PlatformAPI --> Core
 RenderAPI --> Scene
 SDLAdapter --> PlatformAPI
 FilamentAdapter --> RenderAPI
 FilamentAdapter --> PlatformAPI
 SDLAdapter --> SDL3
 FilamentAdapter --> Filament
```
Arrows mean compile-time dependencies. App is composition/orchestration, not a dependency of lower layers. Adapters are private implementations selected by factories at build/runtime. Render API depends on scene only for a convenience bridge; resource and target APIs remain usable independently. No platform-to-render dependency.

| Module | Responsibility | Build target |
|---|---|---|
| Core | IDs, math, errors, logging, clock, byte buffers | pal-core |
| Scene | entity registry, hierarchy, components, queries | pal-scene |
| Platform | windows, events, input, native surface abstraction | pal-platform |
| Render | resources, views, render targets, scene bridge | pal-render |
| SDL adapter | desktop windows and input | private |
| Filament adapter | renderer, GPU resources, glTF | private |
| App | service composition, lifecycle, convenience update | pal |
| Optional | audio, physics, UI, jobs, networking | separate future targets |

## Execution model
App is a convenience facade, not a base class. No required subclassing, callbacks or lifecycle scripts. Services can be used without App. One owner thread per App; platform event pumping and Filament calls on the platform-compatible owner thread (main thread where required). Worker jobs may decode assets but must submit GPU work through owner-thread queues. No hidden gameplay thread. Filament's internal threads are allowed and documented. Initially one interactive platform event dispatcher per process; multiple windows supported later, and headless instances independent.

## Lifecycle
Constructed -> Started -> StopRequested -> Stopped. Failed start rolls back partial initialization and leaves Stopped. start is single-use; stop is idempotent; destructor performs shutdown without throwing. update before start or after stop returns invalid-state error. Close event requests stop, configurable to ignore; no process exit. App does not destroy borrowed windows. Shutdown order: stop submissions, drain jobs, detach scenes, release views and swapchains, release GPU resources and renderer, destroy Filament engine, destroy owned windows, release platform. Never destroy native window before swapchain.

## Ownership
App owns services via unique_ptr/PImpl; noncopyable, nonmovable initially. Scene is a value-like shared-state handle: copying shares the same scene, not a deep clone. App retains a Scene handle on attachment; scene state lives until last owner releases it. Entity is a cheap weak scene reference plus index/generation; stale handles are detected, including cross-scene misuse. Component references are short-lived and invalidated by structural changes; no retained pointers. GPU handles are typed index/generation/device IDs; renderer owns resources, explicit release invalidates handles, physical deletion deferred until safe. Components reference resources, never own GPU objects. Borrowed native surfaces must outlive their attachment; explicit detach required before external destruction.

## Scene design
Scene owns registry; every entity has mandatory Transform. Entity names optional, not unique. Entity IDs stable until deletion; generation increments on reuse. Component storage is type-indexed sparse sets or equivalent; custom components supported with no registration macros. No mandated external ECS dependency. Queries are typed and non-owning; structural mutation during traversal forbidden, use a command buffer. Destroying a parent recursively destroys descendants by default; explicit reparent option available. Reject cycles and cross-scene parents. Local transform is TRS, world = parent world * local. Preserve-local reparent is baseline; preserve-world may fail if decomposition introduces shear. Recompute transforms before render; initial full traversal avoids dirty-tracking bugs with mutable public fields. No automatic gameplay systems.

## Platform/input
SDL3 desktop implementation behind Platform interface. WindowConfig creates owned window; existing PAL Window handle or explicit NativeSurface supports embedding. Surface descriptors carry tagged native handles in an opt-in interop header; validate backend compatibility. Logical size and framebuffer pixel size distinct; resize events update both. Input snapshot has held/pressed/released, mouse delta, wheel, text and gamepad events. pollEvents resets transient state exactly once per call; fixed simulation steps must not repoll. Event queue preserves order and owns payloads. Key codes distinguish physical scancodes and logical keys. Close requests are events, not exit calls.

## Error and compatibility policy
Use std::expected<T, Error> for fallible runtime operations; Error includes category, code, message and optional backend context. Programmer errors assert in debug and report checked errors where feasible; never silently ignore unsupported backends. Constructors perform CPU-only setup; start handles fallible initialization. No exceptions across backend boundaries; allocation failures may throw. No stable binary ABI in v0.x; consumers use compatible compiler/runtime. Semantic versioning after 1.0. No public dependency headers in umbrella include. Public symbols use PAL_API export macro for future shared builds.
