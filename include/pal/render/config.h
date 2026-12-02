#pragma once
namespace pal {
enum class GraphicsAPI { Auto, OpenGL, Vulkan, Metal, None };
struct RendererConfig {
    GraphicsAPI backend = GraphicsAPI::Auto;
    bool vsync = true;
};
} // namespace pal
