package("pal")
    set_description("Portable Applications Library")
    set_license("MIT")
    add_versions("0.1.0", "local")
    add_configs("graphics", {description = "Require Filament", default = true, type = "boolean"})
    add_configs("platform_sdl", {description = "Require SDL", default = true, type = "boolean"})
    on_fetch(function (package, opt)
        local prefix = os.getenv("PAL_SDK") or path.absolute("../../../../..", package:scriptdir())
        local manifest = path.join(prefix, "share/pal/sdk.lua")
        if not os.isfile(manifest) then return end
        local meta = io.load(manifest)
        if meta.plat ~= package:plat() or meta.arch ~= package:arch() then return end
        if package:config("graphics") ~= meta.graphics or package:config("platform_sdl") ~= meta.platform_sdl then return end
        local links = {"pal", "pal-render", "pal-platform", "pal-scene", "pal-core"}
        table.join2(links, meta.vendors)
        if meta.platform_sdl then table.insert(links, "SDL3") end
        local info = {version = "0.1.0", includedirs = {path.join(prefix, "include")},
            linkdirs = {path.join(prefix, "lib"), path.join(prefix, "lib/pal")}, links = links, syslinks = meta.syslinks}
        if meta.platform_sdl and os.getenv("SDL3_ROOT") then
            table.insert(info.linkdirs, path.join(os.getenv("SDL3_ROOT"), "lib"))
        end
        if meta.vulkan and meta.plat == "windows" and os.getenv("VULKAN_SDK") then
            table.insert(info.linkdirs, path.join(os.getenv("VULKAN_SDK"), "Lib"))
        end
        if meta.graphics and meta.plat == "linux" then
            info.cxxflags = {"-stdlib=libc++"}
            info.ldflags = {"-stdlib=libc++"}
        end
        return info
    end)
