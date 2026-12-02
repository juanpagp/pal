set_policy("network.mode", "private")
set_languages("cxx23")
option("graphics", {default = true, showmenu = true})
option("platform_sdl", {default = true, showmenu = true})
add_repositories("pal-installed " .. path.join(os.getenv("PAL_SDK"), "share/pal"))
local graphics = has_config("graphics")
if graphics and is_plat("linux") then
    set_toolchains("clang")
    set_runtimes("c++_shared")
elseif is_plat("windows") then
    set_runtimes(is_mode("debug") and "MDd" or "MD")
end
add_requires("pal 0.1.0", {configs = {graphics = graphics, platform_sdl = has_config("platform_sdl")}})
target("consumer")
    set_kind("binary")
    set_exceptions("cxx")
    add_files("main.cpp")
    add_packages("pal")
    if graphics then add_defines("PAL_CONSUMER_RENDER")
    elseif has_config("platform_sdl") then add_defines("PAL_CONSUMER_WINDOW") end
