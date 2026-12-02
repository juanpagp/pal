# Build and distribution

Use Xmake 3.1.2. To build that version without a system install, unpack the v3.1.2 release source tarball and run `./configure --prefix="$PWD/local" && make -j4 && make install`. Put the resulting local/bin on PATH. On Arch the bundled Linux executable may require a narrow ncurses ABI. The upstream source tarball SHA-256 is `0e068e76c66dddd87573a31b77f37c8c4ebe7d50b0fb48d507dcb902c77e6cc4`. Set `XMAKE_GLOBALDIR` to a local directory if build configuration and caches must stay in the workspace.

## Features and prerequisites

The default desktop build enables SDL and Filament. The two features are independent. Configure each variant with its own build directory and repeat the complete feature selection when running `xmake f`. Use `-m debug` or `-m release`. Core and scene have no third-party dependencies. Graphics on Linux uses the upstream x86-64 Clang/libc++ SDK, X11 and the system OpenGL driver. Use `--vulkan=y` with Vulkan development headers and a loader for explicit Vulkan selection. Use `--vulkan=n` for OpenGL alone.

`cmake -P xmake/dependencies.cmake` downloads SHA-256-checked archives, extracts the Filament 1.81.0 SDK and builds SDL 3.4.18 into .deps/sdl. SDL needs its normal desktop development prerequisites (including X11 development headers on Linux). Set `-DSKIP_SDL=ON` before `-P` to use installed SDL **3.4.18**. Use `-DSKIP_FILAMENT=ON` for SDL-only builds. The ordinary Xmake build reads local headers and archives and runs the local matc. Core-only builds skip dependency setup entirely.

Use `--filament_sdk=/path/to/sdk`, `--sdl_sdk=/path/to/prefix` and, when the host differs from the target, `--matc=/path/to/host/matc`. Match the SDK and host tools to 1.81.0. The supplied desktop binary layout targets x86-64. For Windows the project selects MSVC's dynamic CRT, MD in release and MDd in debug. Supply SDL3.dll on PATH when using a private SDL install. For a private Linux SDL prefix put its lib directory on LD_LIBRARY_PATH and pass the prefix on CMAKE_PREFIX_PATH to external CMake consumers.

## Install and consume

Run `xmake install -o dist` after building. The prefix contains public headers, static PAL archives, precompiled built-in materials embedded in pal-render, the required Filament static libraries for this build, package metadata and notices. SDL remains an external shared dependency of the SDL feature. Copy the entire prefix when relocating. Use separate prefixes for differing targets, toolchains, runtimes, feature sets and build modes.

A CMake 3.24 or newer application links the facade as follows.

```cmake
find_package(PAL 0.1.0 EXACT CONFIG REQUIRED)
add_executable(game main.cpp)
target_link_libraries(game PRIVATE PAL::pal)
```

Set CMAKE_PREFIX_PATH to the prefix. Select Clang before the first configure when consuming a Linux graphics package. The package also exports PAL::core, PAL::scene, PAL::platform and PAL::render. Use the same standard library, toolchain ABI and Windows CRT as the SDK.

For Xmake, set PAL_SDK to the installed prefix and add its local recipe repository. Choose flags matching the installed variant. See the complete external project in [tests/consumer](../tests/consumer/xmake.lua).

```lua
set_languages("cxx23")
add_repositories("pal-installed " .. path.join(os.getenv("PAL_SDK"), "share/pal"))
add_requires("pal 0.1.0", {configs = {graphics = true, platform_sdl = true}})
target("game")
    set_kind("binary")
    add_files("main.cpp")
    add_packages("pal")
```

On Linux use Clang and the c++_shared runtime for graphics consumers. The installed local recipe is the distribution channel for this release. The test consumer sets Xmake's private network mode so it can resolve the SDK offline.

## Backend compatibility and troubleshooting

| Configuration | Evidence on this host |
|---|---|
| Linux x86-64 headless, GCC/libstdc++ | Debug and release lifecycle and scene tests |
| Linux x86-64 SDL 3.4.18 X11/XWayland | Owned/borrowed windows, ordered keyboard and text events, close and resize |
| Linux Filament OpenGL, Clang/libc++ | Window and offscreen pixel tests on radeonsi and llvmpipe |
| Linux Filament Vulkan | Window and offscreen tests on RADV and lavapipe, including display-free offscreen capture |
| Windows x64 | CPU and SDL integration tests cross-built and run under Wine. Native Windows/MSVC graphics unverified |
| macOS Metal and native Wayland graphics | Unsupported by this adapter |

OpenGL needs a reachable X display even for offscreen rendering. Set SDL_VIDEO_DRIVER=x11 to select XWayland explicitly. A compositor may decline window state requests. Read the framebuffer size after polling. A missing Vulkan device returns a checked error. Choose a compatible installed ICD or request OpenGL explicitly. Auto selects OpenGL. Hardware acceleration and display refresh timing depend on the driver.

SDL symbol or version errors usually indicate mixed SDKs. Verify the runtime loader path and the matching headers. Undefined C++ symbols when linking Filament on Linux usually indicate a standard library mismatch or omitted static dependencies. Link through the package metadata.

## Verification and binary variants

For a private SDL installation, set SDL3_ROOT to its prefix when resolving the installed Xmake package. Also set CMAKE_PREFIX_PATH for CMake and the shared-library search path for your OS. With CMake, `find_package(PAL CONFIG REQUIRED COMPONENTS scene)` imports only the scene and core targets. This also works from a desktop SDK on a development system without SDL. Use a matching C++ runtime for every component.

The installed share/pal/sdk.lua lists version, target, build mode, compiler, runtime, enabled features, pinned dependencies and static link order. The CI workflow builds debug and release SDKs from the same Xmake definition, exercises relocated CMake and Xmake consumers, and archives each prefix with a SHA-256 checksum. Windows CI uses a local Mesa software OpenGL implementation for runtime tests. The Linux and Windows jobs can be run by pushing to a GitHub repository with Actions enabled.

The same tests can be run locally with `xmake test -j1`. Run `xmake run pal-test-render vulkan` and `xmake run pal-test-desktop vulkan` for explicit Vulkan cases. Configure a separate Linux debug build with `--policies=build.sanitizer.address,build.sanitizer.undefined` to instrument PAL and its test binaries. The upstream Filament archives retain their distributed instrumentation settings. Run the installed smoke test with `tests/consumer/verify.sh PREFIX y y debug` or the PowerShell counterpart on Windows. Substitute the feature flags and build mode of the installed SDK.

Linux hardware testing used Mesa radeonsi OpenGL and RADV Vulkan on a Radeon RX 6600. Software testing covered llvmpipe OpenGL and lavapipe Vulkan. The Windows x86-64 CPU and SDL window tests were cross-built using MinGW and executed under Wine. Native Windows/MSVC and macOS runtime results are outside the local validation matrix. [Architecture decisions](decisions.md)

Vulkan selection defaults to off in a fresh configuration on every platform. Enable it explicitly with `--vulkan=y` on a machine with the loader and headers. Read the installed `lib/cmake/PAL/PALFeatures.cmake` for the effective selection. Linux PAL archive builds remap both the checkout and configured external SDK include prefixes in debug information. Source-level debugging can map the resulting relative paths locally. Pinned upstream archives retain their vendor build metadata.
