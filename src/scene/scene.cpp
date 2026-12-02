#include <algorithm>
#include <limits>
#include <pal/scene/scene.h>
#include <unordered_map>
#include <utility>

namespace pal {
namespace detail {
struct Node {
    std::string name;
    Transform transform;
    Mat4 world;
    std::optional<unsigned> parent;
    std::vector<unsigned> children;
    std::unordered_map<std::type_index, std::shared_ptr<void>> components;
};
struct Slot {
    unsigned generation = 1;
    std::optional<Node> node;
};
struct SceneState {
    std::string name;
    std::vector<Slot> slots;
    std::vector<unsigned> free;
    std::optional<Entity> camera;
    unsigned traversals{};
    Node* find(EntityId id) {
        if (id.index >= slots.size())
            return nullptr;
        auto& slot = slots[id.index];
        return slot.generation == id.generation && slot.node ? &*slot.node : nullptr;
    }
};
} // namespace detail
namespace {
auto stale() {
    return fail(ErrorCategory::scene, ErrorCode::staleHandle,
                "Entity is expired or belongs to another scene");
}
auto busy() { return fail(ErrorCategory::scene, ErrorCode::busy, "Structural edit during query traversal"); }
} // namespace
bool Entity::valid() const {
    auto s = state_.lock();
    return s && s->find(id_);
}
std::string_view Entity::name() const {
    auto s = state_.lock();
    if (!s || !s->find(id_))
        throw std::logic_error("Expired entity");
    return s->find(id_)->name;
}
Transform& Entity::transform() const {
    auto* value = tryGetComponent<Transform>();
    if (!value)
        throw std::logic_error("Expired entity");
    return *value;
}
const Mat4& Entity::worldTransform() const {
    auto s = state_.lock();
    if (!s || !s->find(id_))
        throw std::logic_error("Expired entity");
    return s->find(id_)->world;
}
void* Entity::component(std::type_index type) const {
    auto s = state_.lock();
    auto* n = s ? s->find(id_) : nullptr;
    if (!n)
        return nullptr;
    if (type == typeid(Transform))
        return &n->transform;
    auto it = n->components.find(type);
    return it == n->components.end() ? nullptr : it->second.get();
}
Status Entity::canInsert(std::type_index type) const {
    auto s = state_.lock();
    if (!s || !s->find(id_))
        return stale();
    if (s->traversals)
        return busy();
    if (type == typeid(Transform) || s->find(id_)->components.contains(type))
        return fail(ErrorCategory::scene, ErrorCode::duplicate, "Entity already has this component");
    return {};
}
Status Entity::insert(std::type_index type, std::shared_ptr<void> value) {
    // A user component constructor may have edited the scene.
    if (auto status = canInsert(type); !status)
        return status;
    state_.lock()->find(id_)->components.emplace(type, std::move(value));
    return {};
}
Status Entity::erase(std::type_index type) {
    auto s = state_.lock();
    if (!s || !s->find(id_))
        return stale();
    if (s->traversals)
        return busy();
    auto retired = s->find(id_)->components.extract(type);
    if (type == typeid(Transform) || retired.empty())
        return fail(ErrorCategory::scene, ErrorCode::invalidArgument, "Mandatory or absent component");
    if (type == typeid(Camera) && s->camera && s->camera->id() == id_)
        s->camera.reset();
    return {};
}
Scene::Scene(std::string name) : state_(std::make_shared<detail::SceneState>()) {
    state_->name = std::move(name);
}
std::string_view Scene::name() const { return state_->name; }
Result<Entity> Scene::tryCreateEntity(std::string name) {
    if (state_->traversals)
        return busy();
    auto& slots = state_->slots;
    unsigned index;
    if (state_->free.empty()) {
        if (slots.size() >= std::numeric_limits<unsigned>::max())
            return fail(ErrorCategory::scene, ErrorCode::invalidState, "Entity capacity exhausted");
        index = static_cast<unsigned>(slots.size());
        slots.emplace_back();
    } else {
        index = state_->free.back();
        state_->free.pop_back();
    }
    slots[index].node.emplace().name = std::move(name);
    return Entity(state_, {index, slots[index].generation});
}
Entity Scene::createEntity(std::string name) {
    auto result = tryCreateEntity(std::move(name));
    if (!result)
        throw std::logic_error(result.error().message);
    return *result;
}
bool Scene::isAlive(Entity e) const { return e.state_.lock() == state_ && state_->find(e.id_); }
Status Scene::lookAtWorld(Entity e, Vec3 target, Vec3 up) {
    if (!isAlive(e))
        return stale();
    auto parent = state_->find(e.id_)->parent;
    if (!parent)
        return e.transform().lookAt(target, up);
    updateTransforms();
    auto inv = inverseAffine(state_->slots[*parent].node->world);
    if (!inv)
        return std::unexpected(inv.error());
    return e.transform().lookAt(transformPoint(*inv, target),
                                transformPoint(*inv, up) - transformPoint(*inv, {}));
}
Status Scene::setParent(Entity child, std::optional<Entity> parent, ReparentMode mode) {
    if (!isAlive(child) || (parent && !isAlive(*parent)))
        return stale();
    if (state_->traversals)
        return busy();
    std::optional<unsigned> next;
    if (parent)
        next = parent->id_.index;
    auto& nodes = state_->slots;
    for (auto p = next; p; p = nodes[*p].node->parent)
        if (*p == child.id_.index)
            return fail(ErrorCategory::scene, ErrorCode::invalidArgument, "Hierarchy cycle");
    auto& old = nodes[child.id_.index].node->parent;
    if (old == next)
        return {};
    std::optional<Transform> local;
    if (mode == ReparentMode::preserveWorld) {
        updateTransforms();
        Mat4 matrix = child.worldTransform();
        if (parent) {
            auto inverse = inverseAffine(parent->worldTransform());
            if (!inverse)
                return std::unexpected(inverse.error());
            matrix = *inverse * matrix;
        }
        auto decomposed = Transform::fromMatrix(matrix);
        if (!decomposed)
            return std::unexpected(decomposed.error());
        local = *decomposed;
    }
    if (next)
        nodes[*next].node->children.push_back(child.id_.index);
    if (old)
        std::erase(nodes[*old].node->children, child.id_.index);
    old = next;
    if (local)
        child.transform() = *local;
    return {};
}
Status Scene::destroy(Entity e, DestroyMode mode) {
    if (!isAlive(e))
        return stale();
    if (state_->traversals)
        return busy();
    auto& nodes = state_->slots;
    auto& root = *nodes[e.id_.index].node;
    std::vector<unsigned> pending{e.id_.index};
    if (mode == DestroyMode::descendants) {
        for (std::size_t i = 0; i < pending.size(); ++i) {
            auto& children = nodes[pending[i]].node->children;
            pending.insert(pending.end(), children.begin(), children.end());
        }
    }
    // Run user destructors only after the entire hierarchy and free list are coherent.
    std::vector<decltype(root.components)> retired(pending.size());
    state_->free.reserve(state_->free.size() + pending.size());
    if (mode == DestroyMode::reparentChildren) {
        if (root.parent) {
            auto& siblings = nodes[*root.parent].node->children;
            siblings.insert(siblings.end(), root.children.begin(), root.children.end());
        }
        for (auto child : root.children)
            nodes[child].node->parent = root.parent;
    }
    if (root.parent)
        std::erase(nodes[*root.parent].node->children, e.id_.index);
    for (size_t i = 0; i < pending.size(); ++i) {
        auto index = pending[i];
        retired[i].swap(nodes[index].node->components);
        if (state_->camera && state_->camera->id().index == index)
            state_->camera.reset();
        nodes[index].node.reset();
        if (++nodes[index].generation)
            state_->free.push_back(index);
    }
    return {};
}
void Scene::updateTransforms() const {
    auto& slots = state_->slots;
    std::vector<unsigned> order;
    for (unsigned i = 0; i < slots.size(); ++i)
        if (slots[i].node && !slots[i].node->parent)
            order.push_back(i);
    for (std::size_t i = 0; i < order.size(); ++i) {
        auto& n = *slots[order[i]].node;
        n.world = n.transform.matrix();
        if (n.parent)
            n.world = slots[*n.parent].node->world * n.world;
        order.insert(order.end(), n.children.begin(), n.children.end());
    }
}
Status Scene::setActiveCamera(Entity e) {
    if (!isAlive(e))
        return stale();
    if (!e.hasComponent<Camera>())
        return fail(ErrorCategory::scene, ErrorCode::invalidArgument, "Camera component required");
    state_->camera = e;
    return {};
}
std::optional<Entity> Scene::activeCamera() const { return state_->camera; }
void Scene::clearActiveCamera() { state_->camera.reset(); }
void Scene::visitState(const std::shared_ptr<detail::SceneState>& s, const std::function<void(Entity)>& fn) {
    struct Guard {
        unsigned& count;
        ~Guard() { --count; }
    } guard{s->traversals};
    ++s->traversals;
    for (unsigned i = 0; i < s->slots.size(); ++i)
        if (s->slots[i].node)
            fn(Entity(s, {i, s->slots[i].generation}));
}
Status CommandBuffer::apply() {
    auto batch = std::exchange(commands_, {});
    for (std::size_t i = 0; i < batch.size(); ++i) {
        auto result = batch[i]();
        if (!result) {
            commands_.insert(commands_.begin(), std::make_move_iterator(batch.begin() + i + 1),
                             std::make_move_iterator(batch.end()));
            return result;
        }
    }
    return {};
}
} // namespace pal
