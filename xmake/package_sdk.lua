-- Install an offline, relocatable SDK. Vendor headers are private to the build.
function main(target)
    import("core.project.config")
    local root = os.projectdir()
    local prefix = target:installdir()
    local share = path.join(prefix, "share/pal")
    local cmake = path.join(prefix, "lib/cmake/PAL")
    local graphics = config.get("graphics")
    local sdl = config.get("platform_sdl")
    local vulkan = graphics and config.get("vulkan")
    os.mkdir(cmake)
    os.mkdir(share)
    os.cp(path.join(root, "LICENSE"), share)
    os.cp(path.join(root, "THIRD_PARTY_NOTICES"), share)
    os.cp(path.join(root, "licenses"), share)
    os.cp(path.join(root, "packages"), share)
    local vendors, syslinks = {}, {}
    if graphics then
        local sdk = path.absolute(config.get("filament_sdk") or ".deps/filament", root)
        import("filament_sdk", {rootdir = path.join(root, "xmake")})
        local layout = filament_sdk(target:plat(), target:arch(), config.mode(), vulkan)
        vendors, syslinks = layout.links, layout.syslinks
        for _, name in ipairs(vendors) do
            local file = target:is_plat("windows") and (name .. ".lib") or ("lib" .. name .. ".a")
            os.cp(path.join(sdk, layout.dir, file), path.join(prefix, "lib/pal", file))
        end
    end
    import("lib.detect.find_tool")
    local program, toolname = target:tool("cxx")
    local compiler = find_tool(toolname, {program = program, version = true})
    local meta = {version = "0.1.0", xmake = "3.1.2", filament = graphics and "1.81.0" or nil,
        sdl = sdl and "3.4.18" or nil, graphics = graphics, platform_sdl = sdl, vulkan = vulkan,
        plat = target:plat(), arch = target:arch(), mode = config.mode(), compiler = toolname,
        compiler_version = compiler and compiler.version, runtime = target:get("runtimes") or "toolchain default",
        vendors = vendors, syslinks = syslinks}
    io.save(path.join(share, "sdk.lua"), meta)
    local flags = string.format("set(PAL_GRAPHICS %s)\nset(PAL_PLATFORM_SDL %s)\nset(PAL_VULKAN %s)\n",
        graphics and "ON" or "OFF", sdl and "ON" or "OFF", vulkan and "ON" or "OFF")
    io.writefile(path.join(cmake, "PALFeatures.cmake"), flags .. "set(_pal_vendors " .. table.concat(vendors, " ") ..
        ")\nset(_pal_syslinks " .. table.concat(syslinks, " ") .. ")\n")
    os.cp(path.join(root, "xmake/PALConfig*.cmake"), cmake)
end
