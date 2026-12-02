#include <pal/core/core.h>
#ifdef PAL_HAS_VULKAN
#include <algorithm>
#include <vulkan/vulkan.h>

namespace pal::gpu {
// Fail before starting Filament's backend thread when the loader has no compatible device.
Status probeVulkan() {
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "PAL";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &app;
    VkInstance instance{};
    auto unavailable = [] {
        return fail(ErrorCategory::render, ErrorCode::featureUnavailable,
                    "Vulkan requires an available graphics device and a Vulkan 1.1 loader", "Vulkan");
    };
    if (vkCreateInstance(&info, nullptr, &instance) != VK_SUCCESS)
        return unavailable();
    struct Guard {
        VkInstance instance;
        ~Guard() { vkDestroyInstance(instance, nullptr); }
    } guard{instance};
    unsigned count = 0;
    if (vkEnumeratePhysicalDevices(instance, &count, nullptr) != VK_SUCCESS || !count)
        return unavailable();
    std::vector<VkPhysicalDevice> devices(count);
    if (vkEnumeratePhysicalDevices(instance, &count, devices.data()) != VK_SUCCESS)
        return unavailable();
    for (auto device : devices) {
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(device, &properties);
        if (properties.apiVersion < VK_API_VERSION_1_1)
            continue;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
        std::vector<VkQueueFamilyProperties> queues(count);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &count, queues.data());
        if (std::ranges::any_of(
                queues, [](const auto& q) { return q.queueCount && (q.queueFlags & VK_QUEUE_GRAPHICS_BIT); }))
            return {};
    }
    return unavailable();
}
} // namespace pal::gpu
#endif
