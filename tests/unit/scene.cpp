#include <pal.h>
#include <stdexcept>
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x))                                                                                            \
            throw std::runtime_error(#x);                                                                    \
    } while (false)
int main() {
    using namespace pal;
    struct Velocity {
        std::unique_ptr<int> speed;
    };
    Scene scene, other;
    auto p = scene.createEntity(), c = scene.createEntity();
    p.transform().position = {1, 0, 0};
    p.transform().scale = {2, 2, 2};
    c.transform().position = {0, 3, 0};
    CHECK(scene.setParent(c, p));
    CHECK(!scene.setParent(p, c) && !scene.setParent(c, other.createEntity()));
    scene.updateTransforms();
    CHECK(c.worldTransform()(1, 3) == 6 && c.worldTransform()(0, 3) == 1);
    auto before = c.worldTransform();
    CHECK(scene.setParent(c, {}, ReparentMode::preserveWorld));
    scene.updateTransforms();
    CHECK(c.worldTransform().data == before.data);
    CHECK(scene.setParent(c, p, ReparentMode::preserveWorld));
    CHECK(scene.lookAtWorld(c, {2, 1, 3}));
    scene.updateTransforms();
    auto pos = transformPoint(c.worldTransform(), {});
    auto aim = transformPoint(c.worldTransform(), {0, 0, -1}) - pos;
    auto perpendicular = cross(aim, Vec3{2, 1, 3} - pos);
    CHECK(dot(aim, Vec3{2, 1, 3} - pos) > 0 && dot(perpendicular, perpendicular) < 1e-8f);
    p.transform().scale = {2, 1, 3};
    CHECK(!scene.setParent(c, {}, ReparentMode::preserveWorld));
    p.transform().scale = {0, 1, 1};
    CHECK(!scene.lookAtWorld(c, {3, 2, 1}));
    c.addComponent<Camera>();
    CHECK(scene.setActiveCamera(c));
    CHECK(!c.tryAddComponent<Camera>() && !c.removeComponent<Transform>());
    CHECK(c.removeComponent<Camera>() && !scene.activeCamera());
    p.addComponent<Velocity>(std::make_unique<int>(4));
    auto retained = std::make_unique<int>(99);
    CHECK(!p.tryAddComponent<Velocity>(std::move(retained)) && retained);
    CommandBuffer commands;
    int visits = 0;
    scene.query<Velocity, Transform>().each([&](Entity e, Velocity& v, Transform&) {
        ++visits;
        CHECK(!e.tryAddComponent<std::unique_ptr<int>>(std::move(retained)) && retained);
        CHECK(*v.speed == 4 && !e.removeComponent<Velocity>() && !scene.tryCreateEntity() &&
              !scene.destroy(e));
        commands.defer([e]() mutable { return e.removeComponent<Velocity>(); });
    });
    CHECK(visits == 1 && commands.apply() && !p.hasComponent<Velocity>());
    CHECK(scene.destroy(p) && !p.valid() && !c.valid());
    CHECK(!c.tryAddComponent<Velocity>(std::move(retained)) && retained);
    auto replacement = scene.createEntity();
    CHECK(replacement.id().index == c.id().index && !scene.destroy(c));
    struct OnRemoval {
        std::function<void()> callback;
        ~OnRemoval() { callback(); }
    };
    bool called = false;
    replacement.addComponent<OnRemoval>([&] {
        called = replacement.valid() && !replacement.hasComponent<OnRemoval>();
        scene.createEntity();
    });
    CHECK(replacement.removeComponent<OnRemoval>() && called);
    auto child = scene.createEntity();
    CHECK(scene.setParent(child, replacement));
    called = false;
    child.addComponent<OnRemoval>([&] {
        called = !child.valid() && !replacement.valid();
        scene.createEntity();
    });
    CHECK(scene.destroy(replacement) && called);
    App app;
    Entity kept;
    {
        Scene local;
        kept = local.createEntity();
        CHECK(app.setScene(local));
    }
    CHECK(kept.valid() && app.start() && app.update());
    app.clearScene();
    CHECK(!kept.valid());
}
