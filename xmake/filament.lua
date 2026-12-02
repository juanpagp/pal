target("pal-render")
    add_defines("PAL_HAS_FILAMENT")
    local sdk = path.absolute(get_config("filament_sdk") or ".deps/filament", os.projectdir())
    local root = os.projectdir()
    add_files(path.join(root, "src/backends/filament/*.cpp"))
    if is_plat("linux") then add_cxxflags("-ffile-prefix-map=" .. sdk .. "=.deps/filament") end
    add_sysincludedirs(path.join(sdk, "include"))
    on_load(function (target)
        import("filament_sdk", {rootdir = path.join(root, "xmake")})
        local layout = filament_sdk(target:plat(), target:arch(), get_config("mode"), has_config("vulkan"))
        target:add("linkdirs", path.join(sdk, layout.dir), {public = true})
        target:add("links", layout.links, {public = true})
        target:add("syslinks", layout.syslinks, {public = true})
    end)
    if has_config("vulkan") then
        add_defines("PAL_HAS_VULKAN")
        if is_plat("windows") and os.getenv("VULKAN_SDK") then
            add_sysincludedirs(path.join(os.getenv("VULKAN_SDK"), "Include"))
            add_linkdirs(path.join(os.getenv("VULKAN_SDK"), "Lib"), {public = true})
        end
    end
    local generated = path.absolute(path.join(get_config("builddir") or "build", "materials"), root)
    add_includedirs(generated)
    local host_matc = get_config("matc")
    before_build(function (target)
        import("core.project.depend")
        local tool = host_matc and #host_matc > 0 and host_matc or path.join(sdk, "bin", is_host("windows") and "matc.exe" or "matc")
        assert(os.isfile(tool), "Missing Filament SDK. Run cmake -P xmake/dependencies.cmake")
        assert(os.iorunv(tool, {"-v"}):trim() == "81", "Expected Filament 1.81.0 host matc")
        for _, name in ipairs({"unlit", "lit"}) do
            local src = path.join(root, "assets/materials", name .. ".mat")
            local out = path.join(generated, name .. ".inc")
            depend.on_changed(function ()
                os.mkdir(generated)
                os.vrunv(tool, {"-f", "header", "-p", "desktop", "-a", "opengl", "-a", "vulkan",
                    "-V", "stereo,skinning,vsm,ssr,motionVectors", "-o", out, src})
            end, {files = {src, tool, path.join(root, "xmake/filament.lua")}, dependfile = target:dependfile(out), changed = not os.isfile(out)})
        end
    end)
target_end()
