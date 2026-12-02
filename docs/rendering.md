# Rendering and assets

Create a renderer directly with `Renderer::create(config, target)` or configure one through App. One renderer owns one Filament engine. Auto chooses OpenGL on the desktop build. To require Vulkan, select it explicitly. A missing adapter, unsupported surface or unavailable backend produces an Error with backend context. Keep submissions, resource creation, polling and destruction on the owner thread.

## Cameras, meshes and lighting

Place a Camera on an entity and call `scene.setActiveCamera(camera)`. A root camera at {0, 2, 2} looking at the origin sees the built-in XZ plane. The vertical field of view defaults to 60 degrees. The viewport's pixel dimensions determine aspect unless Camera::aspect has a value. An explicit RenderView camera must belong to its scene. With no active camera the view clears the target.

MeshRenderer accepts mesh::PLANE, CUBE or SPHERE. A device generates and caches their geometry on first use. Its default gray unlit material works in an empty scene. For custom geometry, pass indexed triangles in MeshData to createMesh. Supply one normal and UV per position or omit the entire attribute. PAL computes missing normals and builds the tangent frame. Keep seams as separate vertices. Pass the resulting handle to MeshRenderer.

For lit shading set MaterialDesc::lit and provide directional, point or spot lighting. Base color and emissive are linear. Metallic and roughness range from zero to one. The normal map takes a linear RGBA8 texture with tangent-space normals encoded in RGB. Pixel uploads require exactly width × height × 4 bytes. Local lights point along local -Z where direction applies. Visibility controls whether an entity contributes to rendering.

The checked-in Filament material sources are in assets/materials. Editing one triggers recompilation with the matching host matc. Its OpenGL and Vulkan packages are embedded into pal-render, including in installed SDKs. The public API exposes material instance parameters. Shaders for loaded glTF assets come from Filament's precompiled ubershader archive.

## glTF and resource ownership

Pass a local .gltf or .glb path to Renderer::loadModel. gltfio loads geometry, materials and supported textures synchronously on the owner thread. Keep relative buffers and images beside the model in their original directory structure. PNG, JPEG and KTX2 providers are registered. Attach the ModelHandle to a ModelRenderer component. Each placement inherits the entity's world transform and gets its own glTF node hierarchy. Instances are reused for the lifetime of the loaded asset. PAL 0.1 exposes static scene placement.

Resource handles include device identity and generation. Release a handle on the creating device. Stale geometry or models are skipped with a diagnostic. A missing material or normal map selects neutral gray. Mirrors retain resources needed by existing submissions and Filament callbacks release upload memory. Removing a component or entity takes effect on the next scene submission. A CPU scene can be rendered by multiple devices. Create device-specific resources separately for each.

## Views, targets and readback

Use the default target, or attach another Extent or NativeSurface. Submit adjacent views for each target in one renderViews call. Viewport coordinates start at the lower left. The first view on a target chooses its clear color. Set viewport and camera per view for split-screen rendering. The result is rendered if any target submitted a frame. A zero-sized target and a rejected beginFrame both skip submission. An unrecoverable device failure ends submissions on that device.

For a PAL Window, App follows framebufferSize and minimizes to zero. For a bare native handle, the host calls resize with the latest pixel dimensions. Imported X11 handles must use the display selected by DISPLAY. Stop the App or detach the target before destroying its native window. Filament owns the graphics context.

readback(view) or readbackViews(views) submits a frame and returns a future for the entire target. All capture views must share a target. The owned image contains tightly packed RGBA8 pixels in rows starting at the top. Handle a busy result by retrying within your application's deadline. Keep polling pollCallbacks on the device thread until the future is ready. Check its Status each time. The offscreen example demonstrates bounded waiting. [Offscreen example](../examples/offscreen/main.cpp)

## Wavefront OBJ and outdoor lighting

`Renderer::loadModel` also accepts a local OBJ. PAL reads positions, UVs, normals, face indices, material libraries and per-face material assignments. It triangulates convex polygons, preserves seams and resolves texture paths relative to their MTL, including Windows path separators. The importer builds a transient glTF representation in memory and uses the same Filament model ownership, placement and release path as GLB. Keep OBJ, MTL and textures in their original relative layout.

MTL diffuse color and maps, dissolve, emissive color/maps, specular color maps and tangent-space normal maps have rendering equivalents. Shininess is approximated as roughness. Diffuse textures use alpha masking for cutout foliage and a dissolve value below one selects blending. A bump slot is interpreted as a tangent-space normal map. Height-to-normal conversion, arbitrary MTL map options, separate opacity masks, free-form surfaces and concave polygon tessellation are outside the importer’s supported subset. Supply triangulated meshes for those polygons. glTF remains the format for explicit PBR parameters. Model loading is synchronous. File, unsupported image type and decoder errors propagate through the result so an application can correct the asset and retry.

Call `renderer.setEnvironment(skyPath, iblPath, intensity)` to use cmgen’s packed HDR KTX1 sky and reflection cubes. The reflection cube supplies the irradiance coefficients. The environment applies to camera views on that renderer. Passing two empty paths removes it. Failed replacement preserves the previous environment. Scene-free views continue to use their clear color. [Working example](../examples/san_miguel/README.md)

A successful target detach retires its cached views and completes the driver barrier. On a detach error, keep the borrowed native window alive. Retry detach for a recoverable failure, or destroy the renderer before releasing the host window after terminal device loss. Once retirement starts the target cannot be submitted or resized.
