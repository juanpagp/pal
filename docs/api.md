# API, ownership and frame timing

Include `<pal.h>` for all portable services. Module headers under include/pal are independently includable. Runtime operations return `Result<T>` or `Status`, both based on std::expected. Inspect error().category, code, message and optional backend context. CPU allocation failures may throw.

## App

AppConfig defaults to an empty service composition. AppConfig::headless explicitly selects PlatformKind::None. Set window to create an owned window, surface to std::ref(existingWindow) or a native token to borrow a surface, or offscreen to request a GPU buffer. Pick one target. Set renderer to request graphics. GraphicsAPI::None disables rendering. Window-only and renderer-only modes are supported.

Construct on the owner thread, attach a scene if desired, then call start once. A failed start is terminal for that App instance. Accessors window(), renderer() and input() return nullable borrowed pointers. requestStop ends isRunning immediately. stop releases services and can be called repeatedly. The destructor also stops the App. A close event requests stop unless stopOnClose is false. Newly constructed headless Apps share no application state.

## Timing

update performs one event poll, honors stop requests, samples a monotonic clock, propagates transforms and submits the default view. The first deltaTime is zero. A manual loop can call pollEvents once, advance its own simulation as many times as needed, call updateScene(seconds) and render. Clock::tick and Timer::elapsed report seconds. The application chooses accumulation, clamping, yielding and display pacing. A Filament presentation call can block. Disabling vsync requests best-effort backend pacing.

## Scene

Copying a Scene shares its CPU registry. App::setScene retains a copy. clearScene releases attachment and render mirrors. Entity contains a weak reference and an index/generation pair. Use isAlive on the intended scene or Entity::valid before accessing an uncertain handle. Entity::name returns a borrowed string_view. transform() and worldTransform() require a live entity and throw logic_error on misuse.

createEntity makes a mandatory Transform. Add arbitrary movable components with addComponent<T>(args...), or use tryAddComponent for checked errors. Duplicate additions fail. removeComponent<Transform> fails. tryGetComponent returns a short-lived pointer. Structural edits may invalidate references. query<T...>().each invokes the supplied function with an Entity and component references in slot order. Each traversal guards against structural changes. Collect commands using CommandBuffer::defer and call apply afterwards. Throwing from a visitor releases the guard.

setParent preserves local TRS. Detach by omitting the parent. Cycles and cross-scene links fail. Destroy defaults to the full subtree. DestroyMode::reparentChildren moves children to their grandparent preserving local TRS. Call updateTransforms before reading cached world transforms. Camera components are selected via setActiveCamera. Destroying the camera or removing its component clears selection. See [scene.h](../include/pal/scene/scene.h).

## Window and input

Window::create produces an independently owned window. Windows opened on the same platform main thread share an SDL dispatcher. pollEvents pumps once and delivers that window's pending events in order. The events() span and input() snapshot belong to the window until its next poll. Physical ScanCode and layout-dependent KeyCode are separate. Repeats preserve held state. TextEvent owns UTF-8 text. Transient key/button edges, text, wheel and motion reset each poll. Gamepad events identify the device and control. Losing focus releases held controls. size() reports logical units and framebufferSize() reports pixels. See [window.h](../include/pal/platform/window.h).

## Threads and lifetimes

Keep each Scene, App, Window and Renderer on its owner thread, including destruction. Use the platform main thread for SDL and graphics. Create headless Apps on separate threads if each owns its own scene and services. Worker threads can prepare MeshData or decode application assets. Move the data to the owner thread before GPU submission. Filament manages internal rendering workers. PAL runs no gameplay workers. A borrowed Window or native handle must survive its attachment. Stop the App or detach the standalone renderer target before the host destroys its window.

## Core conventions

The coordinate system is right-handed, +Y up, -Z forward, in meters. Matrices use column vectors and column-major storage. Quaternions store x/y/z/w. Use Radians internally and degrees/radians at boundaries. Local TRS composes as translation × rotation × scale. Color values are linear. Use fromSRGB and toSRGB for conversion. readFile returns owned bytes or an I/O error. See [math.h](../include/pal/core/math.h).

Pass ReparentMode::preserveWorld to setParent to retain the child's world transform. Singular parent matrices and unrepresentable local shear return an error before changing the hierarchy. Scene::lookAtWorld accepts a world-space target and up direction for a parented entity. Transform::lookAt takes both in parent coordinates.

CommandBuffer::apply consumes commands through the first returned error. Unexecuted commands remain available for another apply. Scene::createEntity and Entity::addComponent throw std::logic_error on invalid structural operations. Their try-prefixed counterparts return checked errors.

The public declarations in [app.h](../include/pal/app/app.h), [scene.h](../include/pal/scene/scene.h), [window.h](../include/pal/platform/window.h) and [renderer.h](../include/pal/render/renderer.h) give the full signatures and descriptor defaults. The [rendering guide](rendering.md) covers view composition and GPU handle lifetimes.

## Embedding in an existing event loop

An SDL host that owns global events should initialize SDL video before creating PAL windows. Poll PAL windows first, then drain the remaining SDL queue in the host. PAL routes recognized events by window ID. Foreign-window events and SDL user events remain queued. In this configuration the host handles global quit and gamepad events. When PAL initializes video itself, it distributes those events to its own windows. A host that needs exclusive control of pumping can supply its native surface and forward framebuffer changes directly.

For Xlib embedding, include `<pal/interop/x11.h>` after the Xlib headers and before `<pal.h>`. This opt-in bridge removes the conflicting Xlib macros `None` and `Status`. Pass `pal::interop::SurfaceAccess::x11(xid, pixels)` to the renderer. The host owns the XID and its display. [Installed consumer example](../tests/consumer/main.cpp)

Checked component insertion validates stale entities, duplicates and traversal restrictions before forwarding constructor arguments. Subtree deletion retires every affected handle before invoking user component destructors. Removing an individual component detaches it from the entity before running its destructor. Cleanup callbacks may therefore query the live registry and create entities on its owner thread. App debug builds assert owner-thread access at lifecycle and service boundaries. Checked runtime errors remain available in both build modes.
