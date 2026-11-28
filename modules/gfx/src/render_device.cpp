#include "device_impl.hpp"
#include "vulkan/surface.hpp"

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace pure::gfx
{
namespace
{
constexpr char const* validation_layer = "VK_LAYER_KHRONOS_validation";

bool
has_instance_layer(char const* name)
{
    std::uint32_t count = 0;
    vkEnumerateInstanceLayerProperties(&count, nullptr);
    std::vector<VkLayerProperties> layers(count);
    vkEnumerateInstanceLayerProperties(&count, layers.data());
    for (auto const& layer : layers)
        if (std::strcmp(layer.layerName, name) == 0) return true;
    return false;
}

bool
has_instance_extension(char const* name)
{
    std::uint32_t count = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> exts(count);
    vkEnumerateInstanceExtensionProperties(nullptr, &count, exts.data());
    for (auto const& ext : exts)
        if (std::strcmp(ext.extensionName, name) == 0) return true;
    return false;
}

bool
has_device_extension(VkPhysicalDevice physical, char const* name)
{
    std::uint32_t count = 0;
    vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> exts(count);
    vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, exts.data());
    for (auto const& ext : exts)
        if (std::strcmp(ext.extensionName, name) == 0) return true;
    return false;
}

VKAPI_ATTR VkBool32 VKAPI_CALL
debug_callback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
               VkDebugUtilsMessageTypeFlagsEXT /*type*/,
               VkDebugUtilsMessengerCallbackDataEXT const* data,
               void* /*user*/)
{
    char const* level =
        (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ? "error" : "warning";
    std::fprintf(stderr, "[vulkan %s] %s\n", level, data->pMessage);
    return VK_FALSE;
}

// Returns a score (higher is better), or -1 if the device is unusable.
int
score_device(VkPhysicalDevice physical, std::uint32_t& queue_family)
{
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physical, &props);
    if (props.apiVersion < VK_API_VERSION_1_3) return -1;
    if (!has_device_extension(physical, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) return -1;

    VkPhysicalDeviceVulkan13Features features13{};
    features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    VkPhysicalDeviceFeatures2 features{};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features.pNext = &features13;
    vkGetPhysicalDeviceFeatures2(physical, &features);
    if (!features13.dynamicRendering || !features13.synchronization2) return -1;

    std::uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families.data());

    // Present support is verified per surface (render_surface); on desktop
    // GPUs the graphics family presents.
    for (std::uint32_t i = 0; i < count; ++i)
    {
        if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
        {
            queue_family = i;
            switch (props.deviceType)
            {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
                return 1000;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
                return 100;
            default:
                return 10;
            }
        }
    }
    return -1;
}
} // namespace

render_device::render_device(render_device_config const& config) : _impl{std::make_unique<impl>()}
{
    auto& d = *_impl;
    vulkan::check(volkInitialize(), "volkInitialize (Vulkan loader not found)");

    // --- instance ---------------------------------------------------------
    std::vector<char const*> extensions{VK_KHR_SURFACE_EXTENSION_NAME,
                                        vulkan::platform_surface_extension()};
    std::vector<char const*> layers;

    bool const debug = config.enable_validation && has_instance_layer(validation_layer) &&
                       has_instance_extension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (config.enable_validation && !debug)
        std::fprintf(stderr, "pure: Vulkan validation layer not available\n");
    if (debug)
    {
        layers.push_back(validation_layer);
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    VkApplicationInfo app{};
    app.sType            = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = config.app_name;
    app.pEngineName      = "pure";
    app.apiVersion       = VK_API_VERSION_1_3;

    VkDebugUtilsMessengerCreateInfoEXT messenger_info{};
    messenger_info.sType           = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    messenger_info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                     VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    messenger_info.messageType     = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                                     VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                     VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    messenger_info.pfnUserCallback = debug_callback;

    VkInstanceCreateInfo instance_info{};
    instance_info.sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instance_info.pNext                   = debug ? &messenger_info : nullptr;
    instance_info.pApplicationInfo        = &app;
    instance_info.enabledLayerCount       = static_cast<std::uint32_t>(layers.size());
    instance_info.ppEnabledLayerNames     = layers.data();
    instance_info.enabledExtensionCount   = static_cast<std::uint32_t>(extensions.size());
    instance_info.ppEnabledExtensionNames = extensions.data();

    vulkan::check(vkCreateInstance(&instance_info, nullptr, &d.instance), "vkCreateInstance");
    volkLoadInstance(d.instance);

    if (debug)
        vulkan::check(
            vkCreateDebugUtilsMessengerEXT(d.instance, &messenger_info, nullptr, &d.messenger),
            "vkCreateDebugUtilsMessengerEXT");

    // --- physical device --------------------------------------------------
    std::uint32_t count = 0;
    vkEnumeratePhysicalDevices(d.instance, &count, nullptr);
    std::vector<VkPhysicalDevice> physicals(count);
    vkEnumeratePhysicalDevices(d.instance, &count, physicals.data());

    int best = -1;
    for (auto physical : physicals)
    {
        std::uint32_t family = 0;
        int           score  = score_device(physical, family);
        if (score > best)
        {
            best           = score;
            d.physical     = physical;
            d.queue_family = family;
        }
    }
    if (!d.physical)
        throw std::runtime_error("pure: no GPU with Vulkan 1.3 (dynamic rendering, sync2) found");

    if (debug)
    {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(d.physical, &props);
        std::fprintf(stderr, "pure: using GPU '%s'\n", props.deviceName);
    }

    // --- logical device ---------------------------------------------------
    float                   priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info{};
    queue_info.sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_info.queueFamilyIndex = d.queue_family;
    queue_info.queueCount       = 1;
    queue_info.pQueuePriorities = &priority;

    VkPhysicalDeviceVulkan13Features features13{};
    features13.sType            = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features13.dynamicRendering = VK_TRUE;
    features13.synchronization2 = VK_TRUE;

    char const* device_extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};

    VkDeviceCreateInfo device_info{};
    device_info.sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    device_info.pNext                   = &features13;
    device_info.queueCreateInfoCount    = 1;
    device_info.pQueueCreateInfos       = &queue_info;
    device_info.enabledExtensionCount   = 1;
    device_info.ppEnabledExtensionNames = device_extensions;

    vulkan::check(vkCreateDevice(d.physical, &device_info, nullptr, &d.device), "vkCreateDevice");
    volkLoadDevice(d.device);
    vkGetDeviceQueue(d.device, d.queue_family, 0, &d.queue);

    // --- allocator --------------------------------------------------------
    VmaVulkanFunctions functions{};
    functions.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    functions.vkGetDeviceProcAddr   = vkGetDeviceProcAddr;

    VmaAllocatorCreateInfo allocator_info{};
    allocator_info.vulkanApiVersion = VK_API_VERSION_1_3;
    allocator_info.physicalDevice   = d.physical;
    allocator_info.device           = d.device;
    allocator_info.instance         = d.instance;
    allocator_info.pVulkanFunctions = &functions;

    vulkan::check(vmaCreateAllocator(&allocator_info, &d.allocator), "vmaCreateAllocator");
}

render_device::~render_device() = default;
} // namespace pure::gfx
