set_xmakever("3.1.2")
set_project("PAL")
set_encodings("utf-8")
set_version("0.1.0")
set_languages("cxx23")
add_rules("mode.debug", "mode.release")
option("graphics", {default = true, showmenu = true, description = "Enable the Filament renderer"})
option("matc", {default = "", showmenu = true, description = "Matching host matc executable (cross builds)"})
option("platform_sdl", {default = true, showmenu = true, description = "Enable SDL3 desktop windows"})
option("vulkan", {default = false, showmenu = true, description = "Enable explicit Vulkan device selection (opt-in)"})
option("filament_sdk", {default = ".deps/filament", showmenu = true})
option("sdl_sdk", {default = ".deps/sdl", showmenu = true})
if has_config("graphics") and is_plat("linux") then
    set_toolchains("clang")
    set_runtimes("c++_shared")
elseif is_plat("windows") then
    set_runtimes(is_mode("debug") and "MDd" or "MD")
end

function pal_library(name)
    target(name)
    set_kind("static")
    set_warnings("all", "extra")
    if is_plat("linux") then
        add_cxxflags("-ffile-prefix-map=" .. os.projectdir() .. "=.")
    end
    set_exceptions("cxx")
    add_includedirs("include", {public = true})
    add_headerfiles("include/(pal/" .. (name:match("pal%-(.*)") or "app") .. "/*.h)")
    if name == "pal-platform" then add_headerfiles("include/(pal/interop/*.h)") end
    if name == "pal" then add_headerfiles("include/(pal.h)") end
end

pal_library("pal-core")
    add_files("src/core/*.cpp")
    on_config(function (target)
        assert(target:check_cxxsnippets({pal_expected = "std::expected<int, int> value{1};"},
            {includes = "expected", configs = {languages = "cxx23"}}), "PAL needs C++23 std::expected")
    end)
target_end()

pal_library("pal-scene")
    add_deps("pal-core")
    add_files("src/scene/*.cpp")
target_end()

function pal_sdl_link()
    local sdk = get_config("sdl_sdk") or ".deps/sdl"
    if os.isdir(sdk) then
        if is_plat("linux") then add_cxxflags("-ffile-prefix-map=" .. path.absolute(sdk) .. "=.deps/sdl") end
        add_includedirs(path.join(sdk, "include"))
        add_linkdirs(path.join(sdk, "lib"), {public = true})
        add_rpathdirs(path.absolute(path.join(sdk, "lib")))
    end
    add_links("SDL3", {public = true})
end

pal_library("pal-platform")
    add_deps("pal-core")
    add_files("src/platform/*.cpp")
    if has_config("platform_sdl") then
        add_defines("PAL_HAS_SDL")
        add_files("src/backends/sdl/*.cpp")
        pal_sdl_link()
    end
target_end()

pal_library("pal-render")
    add_deps("pal-scene", "pal-core")
    add_files("src/render/*.cpp")
    if has_config("graphics") then
        includes("xmake/filament.lua")
    end
target_end()

pal_library("pal")
    add_deps("pal-render", "pal-scene", "pal-core", "pal-platform")
    add_files("src/app/*.cpp")
    after_install(function (target)
        import("package_sdk", {rootdir = path.join(os.projectdir(), "xmake")})
        package_sdk(target)
    end)
target_end()

function pal_program(name, source, test)
    target(name)
    set_kind("binary")
    set_exceptions("cxx")
    add_files(source)
    add_deps("pal")
    on_install(function () end) -- Examples and tests run from the build tree.
    if test then add_tests("default") end
    target_end()
end
pal_program("pal-example-headless", "examples/headless/main.cpp")
pal_program("pal-test-headless", "tests/unit/headless.cpp", true)
pal_program("pal-test-scene", "tests/unit/scene.cpp", true)
pal_program("pal-test-frame", "tests/unit/frame.cpp", true)
if has_config("platform_sdl") then
    pal_program("pal-example-window", "examples/window_only/main.cpp")
    pal_program("pal-test-platform", "tests/integration/platform.cpp", true)
    target("pal-test-platform")
        pal_sdl_link()
    target_end()
end
if has_config("graphics") then
    pal_program("pal-test-render", "tests/integration/render.cpp", true)
    target("pal-test-render")
        add_defines('PAL_TEST_ASSETS="' .. path.unix(path.absolute("tests/assets")) .. '"')
    target_end()
    pal_program("pal-example-offscreen", "examples/offscreen/main.cpp")
    if has_config("platform_sdl") then
        pal_program("pal-example-basic", "examples/basic/main.cpp")
        pal_program("pal-example-san-miguel", "examples/san_miguel/main.cpp")
        target("pal-example-san-miguel")
            set_rundir(path.join(os.projectdir(), "examples/san_miguel/assets"))
        target_end()
        pal_program("pal-example-manual", "examples/manual_loop/main.cpp")
    end
end
if has_config("graphics") and has_config("platform_sdl") then
    pal_program("pal-test-desktop", "tests/integration/desktop.cpp", true)
    target("pal-test-desktop")
        pal_sdl_link()
    target_end()
end
