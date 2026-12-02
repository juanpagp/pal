#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <pal.h>

int main() {
    using namespace pal;
    App app({.window = WindowConfig{.title = "San Miguel"}, .renderer = RendererConfig{}});
    Scene scene{"San Miguel"};
    auto user = scene.createEntity("User");
    user.transform().position = {8, 0, 2};
    auto camera = scene.createEntity("Camera");
    camera.transform().position = {0, 1.6f, 0};
    camera.addComponent<Camera>().verticalFov = radians({60});
    if (!scene.setParent(camera, user))
        return 1;
    if (!scene.setActiveCamera(camera))
        return 1;
    if (auto status = app.setScene(scene); !status) {
        std::cerr << status.error().message << '\n';
        return 1;
    }
    if (auto status = app.start(); !status) {
        std::cerr << status.error().message << '\n';
        return 1;
    }

    auto& device = *app.renderer();
    if (auto sky = device.setEnvironment("sky/sky_skybox.ktx", "sky/sky_ibl.ktx", 15000.0f); !sky) {
        std::cerr << sky.error().message << '\n';
        return 1;
    }
    auto model = device.loadModel("san-miguel.obj");
    if (!model) {
        std::cerr << model.error().message << '\n';
        return 1;
    }
    scene.createEntity("Courtyard").addComponent<ModelRenderer>(*model);
    auto sun = scene.createEntity("Sun");
    if (!sun.transform().lookAt({.5f, -1, .3f}))
        return 1;
    auto& sunlight = sun.addComponent<DirectionalLight>();

    sunlight.intensity = 80000.0f;
    sunlight.color = {1.0f, 0.93f, 0.80f, 1.0f};

    sun.transform().lookAt({1.0f, -0.65f, 0.4f});
    constexpr float moveSpeed = 4;
    constexpr float lookSensitivity = .0025f;
    float yaw = 2.03f; // Face across the courtyard from its west side.
    float pitch = 0;
    bool firstPoll = true;
    auto lastTime = std::chrono::steady_clock::now();

    while (app.isRunning()) {
        if (auto status = app.pollEvents(); !status) {
            std::cerr << status.error().message << '\n';
            return 1;
        }
        if (!app.isRunning())
            break;

        const auto now = std::chrono::steady_clock::now();
        const float dt = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;

        if (const auto* input = app.input()) {
            const auto mouse = firstPoll ? Vec2{} : input->mouseDelta();
            firstPoll = false;
            yaw += mouse.x * lookSensitivity;
            pitch = std::clamp(pitch - mouse.y * lookSensitivity, -1.55f, 1.55f);

            const float forwardInput = float(input->held(ScanCode::w)) - float(input->held(ScanCode::s));
            const float rightInput = float(input->held(ScanCode::d)) - float(input->held(ScanCode::a));
            const float inputLength = std::hypot(forwardInput, rightInput);
            if (inputLength > 0) {
                const Vec3 forward{std::sin(yaw), 0, -std::cos(yaw)};
                const Vec3 right{std::cos(yaw), 0, std::sin(yaw)};
                user.transform().position +=
                    (forward * (forwardInput / inputLength) + right * (rightInput / inputLength)) *
                    (moveSpeed * dt);
            }
            if (input->held(ScanCode::space))
                user.transform().position.y += moveSpeed * dt;
            if (input->held(ScanCode::leftShift) || input->held(ScanCode::rightShift))
                user.transform().position.y -= moveSpeed * dt;
        }

        const Vec3 forward{std::sin(yaw) * std::cos(pitch), std::sin(pitch),
                           -std::cos(yaw) * std::cos(pitch)};
        if (!user.transform().lookAt(user.transform().position + forward))
            return 1;

        if (auto status = app.updateScene(dt); !status) {
            std::cerr << status.error().message << '\n';
            return 1;
        }
        if (auto status = app.render(); !status) {
            std::cerr << status.error().message << '\n';
            return 1;
        }
    }
}
