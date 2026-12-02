#include <iostream>
#include <pal.h>
#include <stdexcept>
#include <thread>
using namespace pal;
using namespace std::chrono_literals;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x))                                                                                            \
            throw std::runtime_error(#x);                                                                    \
    } while (false)
template <class T> T take(Result<T> result) {
    if (!result)
        throw std::runtime_error(result.error().message);
    return std::move(*result);
}
Readback submitCapture(Renderer& renderer, std::span<const RenderView> views,
                       std::chrono::steady_clock::time_point deadline) {
    Result<Readback> read = renderer.readbackViews(views);
    while (!read && read.error().code == ErrorCode::busy && std::chrono::steady_clock::now() < deadline)
        read = renderer.readbackViews(views);
    return take(std::move(read));
}
Image captureViews(Renderer& renderer, std::span<const RenderView> views) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    auto image = submitCapture(renderer, views, deadline);
    while (image.wait_for(0s) != std::future_status::ready) {
        CHECK(std::chrono::steady_clock::now() < deadline);
        CHECK(renderer.pollCallbacks());
        std::this_thread::yield();
    }
    return image.get();
}
Image capture(Renderer& renderer, RenderView view) { return captureViews(renderer, {&view, 1}); }

void checkModelsAndViews(Renderer& renderer) {
    auto dir = std::filesystem::path(PAL_TEST_ASSETS);
    CHECK(!renderer.loadModel(dir / "absent.gltf"));
    for (const char* path : {"textured/invalid.gltf", "textured/invalid.glb", "textured/unsupported.gltf",
                             "textured/missing.gltf", "missing-material.obj"}) {
        auto error = renderer.loadModel(dir / path);
        CHECK(!error && !error.error().message.empty());
        if (std::string_view(path) == "textured/invalid.gltf")
            CHECK(error.error().message.find("broken.png") != std::string::npos);
    }
    auto red = take(renderer.loadModel(dir / "triangle.gltf"));
    auto green = take(renderer.loadModel(dir / "triangle.glb"));
    Scene scene;
    auto camera = scene.createEntity();
    camera.transform().position = {0, 0, 2};
    camera.addComponent<Camera>();
    CHECK(scene.setActiveCamera(camera));
    auto model = scene.createEntity();
    model.addComponent<ModelRenderer>(red);
    auto twin = scene.createEntity();
    twin.addComponent<ModelRenderer>(red);
    twin.transform().position = {2, 0, 0};
    auto target = take(renderer.attach(Extent{160, 80}));
    RenderView left{.scene = scene, .viewport = Viewport{0, 0, 80, 80}, .target = target};
    RenderView right = left;
    right.viewport->left = 80;
    std::array views{left, right};
    auto channel = [](const Image& image, unsigned x, unsigned y, unsigned c) {
        return std::to_integer<unsigned>(image.rgba[(y * image.size.width + x) * 4 + c]);
    };
    auto image = captureViews(renderer, views);
    CHECK((image.size == Extent{160, 80}));
    for (unsigned x : {40u, 120u})
        CHECK(channel(image, x, 40, 0) > 100 && channel(image, x, 40, 1) < 10);
    model.transform().scale = twin.transform().scale = {.5f, .5f, .5f};
    model.transform().position.x = -.55f;
    twin.transform().position.x = .55f;
    image = captureViews(renderer, views);
    CHECK(channel(image, 21, 40, 0) > 100 && channel(image, 59, 40, 0) > 100 &&
          channel(image, 40, 40, 0) == 0);
    model.transform().position = {0, .55f, 0};
    image = captureViews(renderer, views);
    CHECK(channel(image, 40, 21, 0) > 100 && channel(image, 40, 59, 0) == 0);
    model.transform().position = {};
    model.tryGetComponent<ModelRenderer>()->model = green;
    CHECK(scene.destroy(twin));
    image = captureViews(renderer, views);
    CHECK(channel(image, 40, 40, 1) > 100 && channel(image, 120, 40, 0) < 10);
    for (const char* name : {"textured/valid.gltf", "textured/valid.glb", "textured.obj"}) {
        auto textured = take(renderer.loadModel(dir / name));
        model.tryGetComponent<ModelRenderer>()->model = textured;
        auto sun = scene.createEntity();
        sun.addComponent<DirectionalLight>().intensity = 4;
        auto texturedImage = capture(renderer, left);
        CHECK(channel(texturedImage, 40, 40, 1) > 40);
        CHECK(channel(texturedImage, 40, 40, 1) > 2 * channel(texturedImage, 40, 40, 0));
        CHECK(renderer.release(textured) && scene.destroy(sun));
    }
    model.tryGetComponent<ModelRenderer>()->model = green;
    views[1].target = renderer.defaultTarget();
    CHECK(!renderer.readbackViews(views));
    views[1].viewport.reset();
    CHECK(renderer.renderViews(views));
    CHECK(renderer.release(green) && !renderer.release(green));
    image = capture(renderer, left);
    CHECK(channel(image, 40, 40, 1) == 0);
    CHECK(renderer.release(red) && renderer.detach(target));
}
int main(int argc, char**) {
    auto api = argc == 1 ? GraphicsAPI::OpenGL : GraphicsAPI::Vulkan;
    CHECK(!Renderer::create({GraphicsAPI::Metal}, Extent{64, 64}));
    auto device = take(Renderer::create({api, false}, Extent{128, 96}));
    auto& r = *device;
    CHECK(r.backend() == api);
    auto cleared = capture(r, {.clear = {1, 0, 0, 1}});
    CHECK(cleared.rgba.size() == 128 * 96 * 4 && cleared.rgba[0] == std::byte{255} &&
          cleared.rgba[1] == std::byte{0});
    Scene scene;
    auto cam = scene.createEntity();
    cam.transform().position = {0, 2, 2};
    CHECK(cam.transform().lookAt({0, 0, 0}));
    cam.addComponent<Camera>();
    CHECK(scene.setActiveCamera(cam));
    auto plane = scene.createEntity();
    plane.addComponent<MeshRenderer>(mesh::PLANE);
    auto pixel = [](const Image& image, unsigned x, unsigned y) {
        return std::to_integer<int>(image.rgba[4 * (y * image.size.width + x)]);
    };
    auto frame = capture(r, {.scene = scene});
    CHECK(pixel(frame, 64, 48) > 30 && pixel(frame, 0, 0) == 0);
    {
        auto second = take(Renderer::create({api, false}, Extent{128, 96}));
        CHECK(pixel(capture(*second, {.scene = scene}), 64, 48) > 30);
        CHECK(!second->resize(r.defaultTarget(), {1, 1}));
        auto custom = take(r.createMesh(makePrimitive(mesh::SPHERE)));
        CHECK(!second->release(custom));
        plane.tryGetComponent<MeshRenderer>()->mesh = custom;
        CHECK(pixel(capture(*second, {.scene = scene}), 64, 48) == 0);
        CHECK(pixel(capture(r, {.scene = scene}), 64, 48) > 30);
        plane.tryGetComponent<MeshRenderer>()->mesh = mesh::PLANE;
        CHECK(r.release(custom));
        RenderView last{.scene = scene};
        auto pending = submitCapture(*second, {&last, 1}, std::chrono::steady_clock::now() + 10s);
        // Drop the device with both a pending read and an unrendered vertex upload.
        CHECK(second->createMesh(makePrimitive(mesh::CUBE)));
        second.reset();
        CHECK(pending.wait_for(0s) == std::future_status::ready && pixel(pending.get(), 64, 48) > 30);
    }
    auto rowWidth = [&](const Image& image) {
        unsigned width = 0;
        for (unsigned x = 0; x < image.size.width; ++x)
            if (pixel(image, x, image.size.height / 2) > 30)
                ++width;
        return width;
    };
    unsigned width = rowWidth(frame);
    CHECK(r.resize(r.defaultTarget(), {256, 96}));
    CHECK(rowWidth(capture(r, {.scene = scene})) == width);
    cam.tryGetComponent<Camera>()->aspect = 128.f / 96;
    CHECK(rowWidth(capture(r, {.scene = scene})) >= 2 * width - 2);
    auto& cameraSettings = *cam.tryGetComponent<Camera>();
    cameraSettings.aspect.reset();
    cameraSettings.orthographic = true;
    cameraSettings.orthographicHeight = 4;
    CHECK(pixel(capture(r, {.scene = scene}), 128, 48) > 30);
    cameraSettings.orthographic = false;
    CHECK(r.resize(r.defaultTarget(), {128, 96}));
    auto normal = take(r.createTexture(
        {{1, 1}, TextureFormat::rgba8, {std::byte{128}, std::byte{128}, std::byte{255}, std::byte{255}}}));
    auto nonlinear = take(r.createTexture({{1, 1}, TextureFormat::srgb8Alpha8, Bytes(4)}));
    CHECK(!r.createMaterial({.lit = true, .normalMap = nonlinear}) && r.release(nonlinear));
    auto lit = take(r.createMaterial({.lit = true, .normalMap = normal}));
    plane.tryGetComponent<MeshRenderer>()->material = lit;
    auto lamp = scene.createEntity();
    lamp.transform().position = {0, 2, 0};
    CHECK(lamp.transform().lookAt({0, 0, 0}, {0, 0, 1}));
    lamp.addComponent<DirectionalLight>();
    auto directional = pixel(capture(r, {.scene = scene}), 64, 48);
    lamp.addComponent<Visibility>().visible = false;
    auto dark = pixel(capture(r, {.scene = scene}), 64, 48);
    CHECK(directional > 10 && directional > dark);
    lamp.tryGetComponent<Visibility>()->visible = true;
    CHECK(lamp.removeComponent<DirectionalLight>());
    lamp.addComponent<PointLight>();
    CHECK(pixel(capture(r, {.scene = scene}), 64, 48) > dark);
    CHECK(lamp.removeComponent<PointLight>());
    lamp.addComponent<SpotLight>();
    CHECK(pixel(capture(r, {.scene = scene}), 64, 48) > dark);
    lamp.tryGetComponent<SpotLight>()->radius = -1;
    CHECK(!r.readback({.scene = scene}));
    CHECK(scene.destroy(lamp) && r.release(normal) && r.release(lit));
    auto mesh = take(r.createMesh(makePrimitive(mesh::CUBE)));
    auto material = take(r.createMaterial({.baseColor = {1, 0, 0, 1}}));
    auto& mr = *plane.tryGetComponent<MeshRenderer>();
    mr = {mesh, material};
    CHECK(pixel(capture(r, {.scene = scene}), 64, 48) > 100);
    CHECK(r.release(mesh) && !r.release(mesh));
    CHECK(pixel(capture(r, {.scene = scene}), 64, 48) == 0);
    CHECK(r.release(material));
    CHECK(!r.createMesh({}) && !r.createTexture({}));
    checkModelsAndViews(r);
    Entity witnesses[2];
    auto extra = take(r.attach(Extent{32, 32}));
    {
        Scene a, b;
        witnesses[0] = a.createEntity();
        witnesses[1] = b.createEntity();
        for (auto& witness : witnesses)
            witness.addComponent<Camera>();
        CHECK(a.setActiveCamera(witnesses[0]) && b.setActiveCamera(witnesses[1]));
        RenderView pair[] = {{.scene = a}, {.scene = b, .target = extra}};
        CHECK(r.renderViews(pair));
    }
    CHECK(witnesses[0].valid() && witnesses[1].valid());
    CHECK(r.detach(extra) && !witnesses[1].valid() && witnesses[0].valid());
    r.clearScenes();
    CHECK(!witnesses[0].valid());
    auto cube = std::filesystem::path(PAL_TEST_ASSETS) / "white.ktx";
    CHECK(r.setEnvironment(cube, cube, 1));
    CHECK(pixel(capture(r, {.scene = scene}), 0, 0) > 30);
    CHECK(!r.setEnvironment(cube, cube.parent_path() / "triangle.gltf"));
    CHECK(pixel(capture(r, {.scene = scene}), 0, 0) > 30);
    CHECK(r.setEnvironment({}, {}) && pixel(capture(r, {.scene = scene}), 0, 0) == 0);
    auto target = r.defaultTarget();
    CHECK(r.resize(target, {}));
    RenderView view{.scene = scene};
    CHECK(take(r.renderViews({&view, 1})) == FrameResult::skipped);
    CHECK(r.resize(target, {80, 40}));
    CHECK(capture(r, {}).rgba.size() == 80 * 40 * 4);
    CHECK(r.detach(target) && !r.detach(target));
    CHECK(!r.renderViews({&view, 1}));
}
