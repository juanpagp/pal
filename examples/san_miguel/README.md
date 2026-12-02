# San Miguel

Walk through Guillermo M. Leal Llaguno’s furnished courtyard with the camera controls from the basic example. From the PAL source root, use a desktop build with SDL and Filament enabled.

```sh
xmake run pal-example-san-miguel
```

W/S move forward and backward, A/D strafe, and the mouse turns the camera. Space rises and either Shift key descends. Close the window to exit. The camera starts on the west side facing the fountain.

Xmake starts the program in this example’s `assets` directory. When launching the binary directly, use that directory as its working directory. The call to `loadModel("san-miguel.obj")` follows `mtllib san-miguel.mtl` and the relative texture references. The full-detail OBJ is 1.14 GB and contains 9,932,385 faces. Loading and GPU upload happen at startup. A hardware graphics driver is recommended for interactive navigation. If using the repository’s local test environment on Linux, `unset LIBGL_ALWAYS_SOFTWARE` selects the normal driver.

## Assets and attribution

* **San Miguel 2.1** was modeled by Guillermo M. Leal Llaguno of Evolucien Visual. The 2017 revision credits Morgan McGuire, Guedis Cardenas, Michael Mara and Nicholas Hull. The supplied model and textures are available for research and educational use with attribution. Keep the original notice with copies. It documents known inaccuracies in some bump maps and materials. [Model license and credits](assets/license.txt)
* **Kloofendal 48d Partly Cloudy** is an HDR photograph by Greg Zaal, distributed by Poly Haven under CC0. The sample includes a sky cubemap and a prefiltered reflection cubemap with spherical harmonics for diffuse lighting. Both are derived from the 1K HDR. [Source panorama](https://polyhaven.com/a/kloofendal_48d_partly_cloudy) · [Poly Haven license](https://polyhaven.com/license)

The sky is ready to use. To regenerate it with Filament 1.81.0, run the following from the PAL root with the downloaded HDR on disk.

```sh
.deps/filament/bin/cmgen --size=256 --format=ktx \
    --deploy=examples/san_miguel/assets/sky kloofendal_48d_partly_cloudy_1k.hdr
```

The example assets stay in the source showcase. The installed PAL SDK contains the loader and rendering code.
