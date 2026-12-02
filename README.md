# PAL

PAL is a C++23 static library for applications that own their entry point and frame loop. Use the CPU scene library on its own, open an SDL3 window, or submit a scene to Google Filament on a window or offscreen surface.

## Getting started

Install Xmake 3.1.2 and a C++23 compiler with `std::expected`. On x86-64 Linux the graphics SDK uses Clang and libc++. Prepare the pinned dependencies once, then build and run the basic example.

```sh
cmake -P xmake/dependencies.cmake
xmake f -c -y -m release --graphics=y --platform_sdl=y -o build-desktop
xmake
xmake run pal-example-basic
```

The example supplies its own camera, places a gray plane in front of it and runs until the user closes the window. A CPU-only application needs only the compiler and Xmake.

```sh
xmake f -c -y -m debug --graphics=n --platform_sdl=n -o build-headless
xmake
xmake test
xmake run pal-example-headless
xmake install -o dist-headless
```

Start with the [basic application](examples/basic/main.cpp), [manual frame loop](examples/manual_loop/main.cpp) or [headless executable](examples/headless/main.cpp). For installation, toolchain requirements and backend support see the [build guide](docs/build.md). The [API guide](docs/api.md) covers ownership, threading, input snapshots and frame timing. The [rendering guide](docs/rendering.md) covers resources, materials, surfaces and readback.

See the [architecture decisions](docs/decisions.md) for implementation choices and the [implementation status](IMPLEMENTATION_STATUS.md) for tested toolchains, backends and release evidence.

## San Miguel showcase

With the desktop configuration, run `xmake run pal-example-san-miguel` to explore the full-resolution textured courtyard with WASD and mouse look. The example includes its OBJ, MTL, textures and outdoor sky. [Controls, asset credits and license](examples/san_miguel/README.md)
