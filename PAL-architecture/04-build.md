# 04 — Build, packaging and developer workflow

## Choice: xmake
Use xmake as primary project/build/package interface: Lua manifests, dependency management, toolchain detection, build/run/test/install commands. CMake is a compatibility export and may be used privately to build Filament; do not maintain two competing source build definitions. xmake is a proposed choice for Cargo-like ergonomics, not a requirement from the user. Pin supported xmake version in CI and document installation. No mandatory Python/Node toolchain for consumers.

Desired commands (validate exact xmake flags against pinned version):
```sh
xmake f -m debug --graphics=y --platform_sdl=y
xmake
xmake run pal-example-basic
xmake test
xmake f -m release --graphics=n --platform_sdl=n
xmake
xmake install -o ./dist
```
Separate configuration/build output directories or clean reconfigure when changing features. Default desktop developer build enables graphics and SDL. Headless build explicitly disables both. Graphics without SDL supported for offscreen/native embedding when backend permits. Feature flags are build-time; runtime headless in full build is also supported but still links compiled dependencies.

## Repository layout
```
pal/
  xmake.lua
  xmake/                 # feature rules, dependency recipes, packaging
  include/pal.h
  include/pal/{core,scene,platform,render,app,interop}/
  src/{core,scene,platform,render,app}/
  src/backends/{sdl,filament}/
  assets/materials/
  examples/{basic,headless,manual_loop,window_only,offscreen}/
  tests/{unit,integration,consumer}/
  docs/
  packages/p/pal/xmake.lua
  LICENSE
  THIRD_PARTY_NOTICES
```
Targets pal-core, pal-scene, pal-platform, pal-render, pal (facade); disabled modules absent or lightweight API stubs reporting FeatureUnavailable, never vendor-linked. Export public include paths and required static transitive dependencies. Build static first; shared optional later. Use C++23 and check std::expected support in configure. Compiler candidates GCC/Clang/MSVC; CI determines minimum versions. Warnings strict for PAL, not dependencies. Debug symbols, sanitizers on supported toolchains. Avoid global compiler flags leaking to consumers.

## Dependency strategy
SDL3 and Filament pinned to exact releases/commits and checksums. Do not assume an existing xmake Filament package is usable. Implement private package recipe using upstream supported build procedure (potentially CMake/Ninja), or verified compatible upstream binary archives. Pin host tools matc to same Filament version; cross-compilation uses host tool and target libraries separately. Cache by version, target triple, compiler/runtime, feature set and build type. No download during ordinary compilation after dependency setup. Record license notices and transitive dependencies. Reproducible dependency manifest checked into repository; no floating branches. Avoid vendoring generated binaries in git. Offline builds documented once cache is populated.

## Consumer experience (target contract)
```lua
-- application's xmake.lua
set_project("my_game")
set_languages("cxx23")
add_repositories("pal-repo <published repository URL>")
add_requires("pal 0.1.0", {configs = {graphics = true, platform_sdl = true}})
target("my_game")
    set_kind("binary")
    add_files("src/*.cpp")
    add_packages("pal")
```
URL is placeholder; no repository exists yet. Local development uses add_repositories with local recipe path or add_subdirs to source checkout. Package must propagate all required link flags and runtime assets. Install headers, static archives, licenses, material assets (or embed default material), package metadata. Provide relocatable CMake config exporting PAL::pal and component targets; test find_package(PAL CONFIG REQUIRED) from external project. No hardcoded build-machine paths. Windows CRT compatibility and Linux system dependencies documented. A future xmake project template may scaffold a game; no custom PAL CLI in MVP.

## CI
Linux and Windows desktop build + headless, macOS after initial spike. Unit tests on all supported targets; actual GPU smoke on suitable runners, software Vulkan only if validated. Test installed package from clean external consumer, not just in-tree examples. Verify headless binary dependency list contains no SDL/Filament. Publish archives per target/toolchain/config with checksums and compatibility metadata. No promise of universal binary portability across C++ runtimes.
