#pragma once
#include <memory>
#include <pal/scene/components.h>
#include <stdexcept>
#include <typeindex>

namespace pal {
namespace detail {
struct SceneState;
}
struct EntityId {
    std::uint32_t index{}, generation{};
    bool operator==(const EntityId&) const = default;
};
/// Weak reference to a generation in one specific scene.
class PAL_API Entity {
    friend class Scene;
    std::weak_ptr<detail::SceneState> state_;
    EntityId id_;
    Entity(const std::shared_ptr<detail::SceneState>& state, EntityId id) : state_(state), id_(id) {}
    void* component(std::type_index type) const;
    Status canInsert(std::type_index type) const;
    Status insert(std::type_index type, std::shared_ptr<void> value);
    Status erase(std::type_index type);

  public:
    Entity() = default;
    bool valid() const;
    EntityId id() const { return id_; }
    std::string_view name() const;
    Transform& transform() const;
    /// Cached result of the last Scene::updateTransforms.
    const Mat4& worldTransform() const;
    template <class T> T* tryGetComponent() const { return static_cast<T*>(component(typeid(T))); }
    template <class T> bool hasComponent() const { return tryGetComponent<T>() != nullptr; }
    template <class T, class... Args> Result<std::reference_wrapper<T>> tryAddComponent(Args&&... args) {
        if (auto status = canInsert(typeid(T)); !status)
            return std::unexpected(status.error());
        auto value = std::make_shared<T>(std::forward<Args>(args)...);
        auto& ref = *value;
        if (auto status = insert(typeid(T), std::move(value)); !status)
            return std::unexpected(status.error());
        return std::ref(ref);
    }
    template <class T, class... Args> T& addComponent(Args&&... args) {
        auto result = tryAddComponent<T>(std::forward<Args>(args)...);
        if (!result)
            throw std::logic_error(result.error().message);
        return result->get();
    }
    template <class T> Status removeComponent() { return erase(typeid(T)); }
};

template <class... T> class Query;
enum class ReparentMode { preserveLocal, preserveWorld };
enum class DestroyMode { descendants, reparentChildren };
/// Copies share registry ownership. Structural edits during query traversal return busy.
class PAL_API Scene {
    std::shared_ptr<detail::SceneState> state_;
    template <class...> friend class Query;
    static void visitState(const std::shared_ptr<detail::SceneState>& state,
                           const std::function<void(Entity)>& visitor);

  public:
    explicit Scene(std::string name = {});
    std::string_view name() const;
    bool operator==(const Scene& other) const { return state_ == other.state_; }
    Result<Entity> tryCreateEntity(std::string name = {});
    Entity createEntity(std::string name = {});
    bool isAlive(Entity entity) const;
    Status destroy(Entity entity, DestroyMode mode = DestroyMode::descendants);
    Status setParent(Entity child, std::optional<Entity> parent = {},
                     ReparentMode mode = ReparentMode::preserveLocal);
    Status lookAtWorld(Entity entity, Vec3 target, Vec3 up = {0, 1, 0});
    Status setActiveCamera(Entity entity);
    std::optional<Entity> activeCamera() const;
    void clearActiveCamera();
    void updateTransforms() const;
    template <class... T> Query<T...> query() const { return Query<T...>(state_); }
};
template <class... T> class Query {
    friend class Scene;
    std::weak_ptr<detail::SceneState> state_;
    explicit Query(const std::shared_ptr<detail::SceneState>& state) : state_(state) {}

  public:
    template <class Fn> void each(Fn&& fn) const {
        auto state = state_.lock();
        if (!state)
            throw std::logic_error("Query scene expired");
        Scene::visitState(state, [&](Entity e) {
            if ((e.hasComponent<T>() && ...))
                std::invoke(fn, e, *e.tryGetComponent<T>()...);
        });
    }
};
/// Commands run in submission order after traversal. On failure later commands remain queued.
class PAL_API CommandBuffer {
    std::vector<std::function<Status()>> commands_;

  public:
    void defer(std::function<Status()> command) { commands_.push_back(std::move(command)); }
    Status apply();
};
} // namespace pal
