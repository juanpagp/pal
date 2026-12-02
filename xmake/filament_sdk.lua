-- The Linux and MSVC releases contain different static archives.
function main(plat, arch, mode, vulkan)
    assert((plat == "linux" or plat == "windows") and (arch == "x86_64" or arch == "x64"),
        "The pinned Filament SDK requires x86-64 Linux or Windows")
    local links = {"gltfio_core", "uberarchive", "uberzlib", "ktxreader", "image", "basis_transcoder", "dracodec",
        "stb", "mikktspace", "filament", "backend", "bluegl", "bluevk", "filabridge", "filaflat", "utils",
        "geometry", "smol-v", "shaders", "ibl", "meshoptimizer"}
    local syslinks, dir
    if plat == "windows" then
        dir = path.join("lib/x86_64", mode == "debug" and "mdd" or "md")
        if mode == "debug" then table.insert(links, "matdbg") end
        syslinks = {"gdi32", "user32", "opengl32", "shlwapi", "shell32", "ws2_32"}
    else
        dir = "lib/x86_64"
        table.insert(links, "webgpu_dawn")
        syslinks = {"X11", "dl", "pthread"}
    end
    table.join2(links, {"abseil", "zstd", "perfetto"})
    if vulkan then table.insert(syslinks, plat == "windows" and "vulkan-1" or "vulkan") end
    return {dir = dir, links = links, syslinks = syslinks}
end
