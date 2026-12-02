#include <pal/scene/scene.h>

int main() {
    pal::Scene scene;
    auto entity = scene.createEntity("camera");
    entity.addComponent<pal::Camera>();
    return scene.setActiveCamera(entity) && scene.activeCamera()->valid() ? 0 : 1;
}
