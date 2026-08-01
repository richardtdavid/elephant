#include "renderer/renderer.h"

#include "core/logger.h"
#include "renderer/builtin_shaders.h"
#include "renderer/vulkan_buffer.h"
#include "renderer/vulkan_image.h"
#include "renderer/vulkan_texture.h"

#include <stddef.h>
#include <string.h>

#define FRAMES_IN_FLIGHT 2U
#define INVALID_QUEUE_FAMILY ((u32)~0U)

typedef struct swapchain_support {
    VkSurfaceCapabilitiesKHR capabilities;
    VkSurfaceFormatKHR* formats;
    u32 format_count;
    VkPresentModeKHR* present_modes;
    u32 present_mode_count;
} swapchain_support;

typedef struct renderer_vertex {
    f32 position[3];
    f32 color[3];
    f32 texture_coordinates[2];
} renderer_vertex;

typedef struct renderer_push_constants {
    f32 camera_position[4];
    f32 camera_state[4];
} renderer_push_constants;

static const renderer_vertex cube_vertices[] = {
    {{-0.5f, -0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}},
    {{-0.5f,  0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},
    {{ 0.5f,  0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}},
    {{ 0.5f, -0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},

    {{-0.5f, -0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}},
    {{ 0.5f, -0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},
    {{ 0.5f,  0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}},
    {{-0.5f,  0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},

    {{-0.5f, -0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}},
    {{-0.5f, -0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},
    {{-0.5f,  0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}},
    {{-0.5f,  0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},

    {{ 0.5f, -0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}},
    {{ 0.5f,  0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},
    {{ 0.5f,  0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}},
    {{ 0.5f, -0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},

    {{-0.5f,  0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}},
    {{-0.5f,  0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},
    {{ 0.5f,  0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}},
    {{ 0.5f,  0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},

    {{-0.5f, -0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f}},
    {{ 0.5f, -0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.0f}},
    {{ 0.5f, -0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f}},
    {{-0.5f, -0.5f,  0.5f}, {1.0f, 1.0f, 1.0f}, {0.0f, 1.0f}}
};

static const u16 cube_indices[] = {
     0,  1,  2,  2,  3,  0,
     4,  5,  6,  6,  7,  4,
     8,  9, 10, 10, 11,  8,
    12, 13, 14, 14, 15, 12,
    16, 17, 18, 18, 19, 16,
    20, 21, 22, 22, 23, 20
};

typedef struct renderer_state {
    platform_state* platform;
    VkInstance instance;
#if defined(_DEBUG)
    VkDebugUtilsMessengerEXT debug_messenger;
#endif
    VkSurfaceKHR surface;
    VkPhysicalDevice physical_device;
    u32 graphics_queue_family;
    u32 present_queue_family;
    VkDevice device;
    VkQueue graphics_queue;
    VkQueue present_queue;

    VkSwapchainKHR swapchain;
    VkFormat swapchain_format;
    VkExtent2D swapchain_extent;
    VkImage* swapchain_images;
    VkImageView* swapchain_image_views;
    vulkan_image* depth_images;
    VkFormat depth_format;
    VkFramebuffer* framebuffers;
    VkFence* image_fences;
    VkSemaphore* render_finished;
    u32 swapchain_image_count;
    VkRenderPass render_pass;
    VkPipelineLayout pipeline_layout;
    VkPipeline graphics_pipeline;
    VkDescriptorSetLayout texture_descriptor_layout;
    VkDescriptorPool descriptor_pool;
    VkDescriptorSet texture_descriptor_set;

    VkCommandPool command_pool;
    VkCommandBuffer command_buffers[FRAMES_IN_FLIGHT];
    vulkan_buffer vertex_buffer;
    vulkan_buffer index_buffer;
    vulkan_texture checker_texture;
    u32 index_count;
    VkSemaphore image_available[FRAMES_IN_FLIGHT];
    VkFence in_flight[FRAMES_IN_FLIGHT];
    u32 current_frame;

    u32 width;
    u32 height;
    f64 animation_start_time;
    f32 camera_position[3];
    f32 camera_yaw;
    f32 camera_pitch;
    b8 framebuffer_resized;
    b8 initialized;
} renderer_state;

static renderer_state state;

static void* allocate_array(u32 count, u64 element_size) {
    if (count == 0 || element_size == 0 || (u64)count > (~(u64)0) / element_size) {
        return 0;
    }

    u64 size = (u64)count * element_size;
    void* memory = platform_allocate(size, FALSE);
    if (memory) {
        platform_zero_memory(memory, size);
    }
    return memory;
}

static void free_array(void* memory) {
    if (memory) {
        platform_free(memory, FALSE);
    }
}

#if defined(_DEBUG)
static VKAPI_ATTR VkBool32 VKAPI_CALL debug_callback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT type,
    const VkDebugUtilsMessengerCallbackDataEXT* callback_data,
    void* user_data
) {
    (void)type;
    (void)user_data;

    const char* message = callback_data && callback_data->pMessage
        ? callback_data->pMessage
        : "Vulkan validation message unavailable.";
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        EPHERROR("Vulkan validation: %s", message);
    } else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        EPHWARN("Vulkan validation: %s", message);
    } else {
        EPHDEBUG("Vulkan validation: %s", message);
    }
    return VK_FALSE;
}

static VkDebugUtilsMessengerCreateInfoEXT debug_messenger_create_info(void) {
    VkDebugUtilsMessengerCreateInfoEXT create_info = {
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                           VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        .pfnUserCallback = debug_callback
    };
    return create_info;
}

static b8 create_debug_messenger(void) {
    PFN_vkCreateDebugUtilsMessengerEXT create_messenger =
        (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
            state.instance,
            "vkCreateDebugUtilsMessengerEXT"
        );
    if (!create_messenger) {
        EPHWARN("Vulkan debug-utils creation function is unavailable.");
        return TRUE;
    }

    VkDebugUtilsMessengerCreateInfoEXT create_info = debug_messenger_create_info();
    VkResult result = create_messenger(state.instance, &create_info, 0, &state.debug_messenger);
    if (result != VK_SUCCESS) {
        state.debug_messenger = VK_NULL_HANDLE;
        EPHWARN("Vulkan debug messenger creation failed (%d); continuing without it.", (i32)result);
    }
    return TRUE;
}

static void destroy_debug_messenger(void) {
    if (!state.debug_messenger) {
        return;
    }

    PFN_vkDestroyDebugUtilsMessengerEXT destroy_messenger =
        (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
            state.instance,
            "vkDestroyDebugUtilsMessengerEXT"
        );
    if (destroy_messenger) {
        destroy_messenger(state.instance, state.debug_messenger, 0);
    }
    state.debug_messenger = VK_NULL_HANDLE;
}
#endif

static b8 create_instance(const char* application_name) {
    u32 extension_count = 0;
    VkResult result = vkEnumerateInstanceExtensionProperties(0, &extension_count, 0);
    if (result != VK_SUCCESS) {
        EPHERROR("Could not enumerate Vulkan instance extensions (%d).", (i32)result);
        return FALSE;
    }

    VkExtensionProperties* available_extensions = 0;
    if (extension_count > 0) {
        available_extensions = allocate_array(extension_count, sizeof(*available_extensions));
        if (!available_extensions) {
            EPHERROR("Could not allocate Vulkan instance extension list.");
            return FALSE;
        }
        result = vkEnumerateInstanceExtensionProperties(0, &extension_count, available_extensions);
        if (result != VK_SUCCESS) {
            EPHERROR("Could not read Vulkan instance extensions (%d).", (i32)result);
            free_array(available_extensions);
            return FALSE;
        }
    }

    const char* surface_extension = platform_get_vulkan_surface_extension();
    if (!surface_extension) {
        EPHERROR("Platform did not provide a Vulkan surface extension.");
        free_array(available_extensions);
        return FALSE;
    }

    b8 has_surface = FALSE;
    b8 has_platform_surface = FALSE;
#if defined(_DEBUG)
    b8 has_debug_utils = FALSE;
#endif
    for (u32 i = 0; i < extension_count; ++i) {
        const char* name = available_extensions[i].extensionName;
        if (strcmp(name, VK_KHR_SURFACE_EXTENSION_NAME) == 0) {
            has_surface = TRUE;
        }
        if (strcmp(name, surface_extension) == 0) {
            has_platform_surface = TRUE;
        }
#if defined(_DEBUG)
        if (strcmp(name, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0) {
            has_debug_utils = TRUE;
        }
#endif
    }

    if (!has_surface || !has_platform_surface) {
        EPHERROR("Required Vulkan surface extensions are unavailable.");
        free_array(available_extensions);
        return FALSE;
    }

    const char* extensions[3] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        surface_extension,
        0
    };
    u32 enabled_extension_count = 2;
    const char* enabled_layers[1] = {0};
    u32 enabled_layer_count = 0;
#if defined(_DEBUG)
    b8 enable_validation = FALSE;
    u32 layer_count = 0;
    result = vkEnumerateInstanceLayerProperties(&layer_count, 0);
    if (result == VK_SUCCESS && layer_count > 0) {
        VkLayerProperties* layers = allocate_array(layer_count, sizeof(*layers));
        if (layers) {
            result = vkEnumerateInstanceLayerProperties(&layer_count, layers);
            if (result == VK_SUCCESS) {
                for (u32 i = 0; i < layer_count; ++i) {
                    if (strcmp(layers[i].layerName, "VK_LAYER_KHRONOS_validation") == 0) {
                        enable_validation = TRUE;
                        break;
                    }
                }
            }
            free_array(layers);
        }
    }

    if (enable_validation) {
        enabled_layers[enabled_layer_count++] = "VK_LAYER_KHRONOS_validation";
        if (has_debug_utils) {
            extensions[enabled_extension_count++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
        } else {
            EPHWARN("Vulkan validation enabled without debug-utils messenger support.");
        }
    } else {
        EPHWARN("Vulkan validation layer unavailable; continuing without validation.");
    }
#endif

    VkApplicationInfo application_info = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = application_name,
        .applicationVersion = VK_MAKE_VERSION(1, 0, 0),
        .pEngineName = "Elephant",
        .engineVersion = VK_MAKE_VERSION(1, 0, 0),
        .apiVersion = VK_API_VERSION_1_0
    };
    VkInstanceCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &application_info,
        .enabledLayerCount = enabled_layer_count,
        .ppEnabledLayerNames = enabled_layer_count ? enabled_layers : 0,
        .enabledExtensionCount = enabled_extension_count,
        .ppEnabledExtensionNames = extensions
    };
#if defined(_DEBUG)
    VkDebugUtilsMessengerCreateInfoEXT debug_create_info;
    if (enable_validation && has_debug_utils) {
        debug_create_info = debug_messenger_create_info();
        create_info.pNext = &debug_create_info;
    }
#endif

    VkInstance instance = VK_NULL_HANDLE;
    result = vkCreateInstance(&create_info, 0, &instance);
    free_array(available_extensions);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan instance creation failed (%d).", (i32)result);
        return FALSE;
    }
    state.instance = instance;

#if defined(_DEBUG)
    if (enable_validation && has_debug_utils) {
        create_debug_messenger();
    }
#endif
    return TRUE;
}

static b8 create_surface(void) {
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (!platform_create_vulkan_surface(state.platform, state.instance, 0, &surface)) {
        EPHERROR("Vulkan platform surface creation failed.");
        return FALSE;
    }
    state.surface = surface;
    return TRUE;
}

static b8 find_queue_families(
    VkPhysicalDevice device,
    u32* graphics_family,
    u32* present_family
) {
    u32 family_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count, 0);
    if (family_count == 0) {
        return FALSE;
    }

    VkQueueFamilyProperties* families = allocate_array(family_count, sizeof(*families));
    if (!families) {
        return FALSE;
    }
    vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count, families);

    *graphics_family = INVALID_QUEUE_FAMILY;
    *present_family = INVALID_QUEUE_FAMILY;
    for (u32 i = 0; i < family_count; ++i) {
        if (families[i].queueCount > 0 && (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
            *graphics_family = i;
        }

        VkBool32 present_supported = VK_FALSE;
        VkResult result = vkGetPhysicalDeviceSurfaceSupportKHR(
            device,
            i,
            state.surface,
            &present_supported
        );
        if (result == VK_SUCCESS && families[i].queueCount > 0 && present_supported) {
            *present_family = i;
        }
        if (*graphics_family != INVALID_QUEUE_FAMILY &&
            *present_family != INVALID_QUEUE_FAMILY) {
            break;
        }
    }

    free_array(families);
    return *graphics_family != INVALID_QUEUE_FAMILY &&
           *present_family != INVALID_QUEUE_FAMILY;
}

static b8 device_supports_swapchain(VkPhysicalDevice device) {
    u32 extension_count = 0;
    VkResult result = vkEnumerateDeviceExtensionProperties(device, 0, &extension_count, 0);
    if (result != VK_SUCCESS || extension_count == 0) {
        return FALSE;
    }

    VkExtensionProperties* extensions = allocate_array(extension_count, sizeof(*extensions));
    if (!extensions) {
        return FALSE;
    }
    result = vkEnumerateDeviceExtensionProperties(device, 0, &extension_count, extensions);

    b8 found = FALSE;
    if (result == VK_SUCCESS) {
        for (u32 i = 0; i < extension_count; ++i) {
            if (strcmp(extensions[i].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
                found = TRUE;
                break;
            }
        }
    }
    free_array(extensions);
    return found;
}

static b8 device_has_swapchain_support(VkPhysicalDevice device) {
    u32 format_count = 0;
    u32 present_mode_count = 0;
    VkResult result = vkGetPhysicalDeviceSurfaceFormatsKHR(
        device,
        state.surface,
        &format_count,
        0
    );
    if (result != VK_SUCCESS || format_count == 0) {
        return FALSE;
    }
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(
        device,
        state.surface,
        &present_mode_count,
        0
    );
    return result == VK_SUCCESS && present_mode_count > 0;
}

static b8 select_physical_device(void) {
    u32 device_count = 0;
    VkResult result = vkEnumeratePhysicalDevices(state.instance, &device_count, 0);
    if (result != VK_SUCCESS || device_count == 0) {
        EPHERROR("No Vulkan physical devices are available (%d).", (i32)result);
        return FALSE;
    }

    VkPhysicalDevice* devices = allocate_array(device_count, sizeof(*devices));
    if (!devices) {
        EPHERROR("Could not allocate Vulkan physical device list.");
        return FALSE;
    }
    result = vkEnumeratePhysicalDevices(state.instance, &device_count, devices);
    if (result != VK_SUCCESS) {
        EPHERROR("Could not enumerate Vulkan physical devices (%d).", (i32)result);
        free_array(devices);
        return FALSE;
    }

    for (u32 i = 0; i < device_count; ++i) {
        u32 graphics_family = INVALID_QUEUE_FAMILY;
        u32 present_family = INVALID_QUEUE_FAMILY;
        if (find_queue_families(devices[i], &graphics_family, &present_family) &&
            device_supports_swapchain(devices[i]) &&
            device_has_swapchain_support(devices[i])) {
            state.physical_device = devices[i];
            state.graphics_queue_family = graphics_family;
            state.present_queue_family = present_family;

            VkPhysicalDeviceProperties properties;
            vkGetPhysicalDeviceProperties(devices[i], &properties);
            EPHINFO("Using Vulkan device: %s", properties.deviceName);
            break;
        }
    }

    free_array(devices);
    if (!state.physical_device) {
        EPHERROR("No Vulkan device supports graphics, presentation, and VK_KHR_swapchain.");
        return FALSE;
    }
    return TRUE;
}

static b8 create_logical_device(void) {
    f32 priority = 1.0f;
    VkDeviceQueueCreateInfo queue_create_infos[2] = {
        {
            .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
            .queueFamilyIndex = state.graphics_queue_family,
            .queueCount = 1,
            .pQueuePriorities = &priority
        },
        {
            .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
            .queueFamilyIndex = state.present_queue_family,
            .queueCount = 1,
            .pQueuePriorities = &priority
        }
    };
    u32 queue_create_info_count = state.graphics_queue_family == state.present_queue_family ? 1 : 2;
    const char* extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkPhysicalDeviceFeatures features = {0};
    VkDeviceCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = queue_create_info_count,
        .pQueueCreateInfos = queue_create_infos,
        .enabledExtensionCount = 1,
        .ppEnabledExtensionNames = extensions,
        .pEnabledFeatures = &features
    };

    VkDevice device = VK_NULL_HANDLE;
    VkResult result = vkCreateDevice(state.physical_device, &create_info, 0, &device);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan logical device creation failed (%d).", (i32)result);
        return FALSE;
    }
    state.device = device;

    vkGetDeviceQueue(state.device, state.graphics_queue_family, 0, &state.graphics_queue);
    vkGetDeviceQueue(state.device, state.present_queue_family, 0, &state.present_queue);
    return TRUE;
}

static void free_swapchain_support(swapchain_support* support) {
    free_array(support->formats);
    free_array(support->present_modes);
    support->formats = 0;
    support->present_modes = 0;
    support->format_count = 0;
    support->present_mode_count = 0;
}

static b8 query_swapchain_support(swapchain_support* support) {
    platform_zero_memory(support, sizeof(*support));
    VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
        state.physical_device,
        state.surface,
        &support->capabilities
    );
    if (result != VK_SUCCESS) {
        EPHERROR("Could not query Vulkan surface capabilities (%d).", (i32)result);
        return FALSE;
    }

    result = vkGetPhysicalDeviceSurfaceFormatsKHR(
        state.physical_device,
        state.surface,
        &support->format_count,
        0
    );
    if (result != VK_SUCCESS || support->format_count == 0) {
        EPHERROR("Vulkan surface has no supported formats (%d).", (i32)result);
        return FALSE;
    }
    support->formats = allocate_array(support->format_count, sizeof(*support->formats));
    if (!support->formats) {
        EPHERROR("Could not allocate Vulkan surface format list.");
        return FALSE;
    }
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(
        state.physical_device,
        state.surface,
        &support->format_count,
        support->formats
    );
    if (result != VK_SUCCESS) {
        EPHERROR("Could not read Vulkan surface formats (%d).", (i32)result);
        free_swapchain_support(support);
        return FALSE;
    }

    result = vkGetPhysicalDeviceSurfacePresentModesKHR(
        state.physical_device,
        state.surface,
        &support->present_mode_count,
        0
    );
    if (result != VK_SUCCESS || support->present_mode_count == 0) {
        EPHERROR("Vulkan surface has no supported present modes (%d).", (i32)result);
        free_swapchain_support(support);
        return FALSE;
    }
    support->present_modes = allocate_array(
        support->present_mode_count,
        sizeof(*support->present_modes)
    );
    if (!support->present_modes) {
        EPHERROR("Could not allocate Vulkan present mode list.");
        free_swapchain_support(support);
        return FALSE;
    }
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(
        state.physical_device,
        state.surface,
        &support->present_mode_count,
        support->present_modes
    );
    if (result != VK_SUCCESS) {
        EPHERROR("Could not read Vulkan present modes (%d).", (i32)result);
        free_swapchain_support(support);
        return FALSE;
    }
    return TRUE;
}

static VkSurfaceFormatKHR choose_surface_format(const swapchain_support* support) {
    if (support->format_count == 1 && support->formats[0].format == VK_FORMAT_UNDEFINED) {
        VkSurfaceFormatKHR format = {
            .format = VK_FORMAT_B8G8R8A8_UNORM,
            .colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR
        };
        return format;
    }

    for (u32 i = 0; i < support->format_count; ++i) {
        if (support->formats[i].format == VK_FORMAT_B8G8R8A8_UNORM &&
            support->formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            return support->formats[i];
        }
    }
    return support->formats[0];
}

static VkPresentModeKHR choose_present_mode(const swapchain_support* support) {
    for (u32 i = 0; i < support->present_mode_count; ++i) {
        if (support->present_modes[i] == VK_PRESENT_MODE_MAILBOX_KHR) {
            return VK_PRESENT_MODE_MAILBOX_KHR;
        }
    }
    return VK_PRESENT_MODE_FIFO_KHR;
}

static u32 clamp_u32(u32 value, u32 minimum, u32 maximum) {
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

static VkExtent2D choose_extent(const VkSurfaceCapabilitiesKHR* capabilities) {
    if (capabilities->currentExtent.width != (u32)~0U) {
        return capabilities->currentExtent;
    }

    VkExtent2D extent = {
        .width = clamp_u32(
            state.width,
            capabilities->minImageExtent.width,
            capabilities->maxImageExtent.width
        ),
        .height = clamp_u32(
            state.height,
            capabilities->minImageExtent.height,
            capabilities->maxImageExtent.height
        )
    };
    return extent;
}

static VkCompositeAlphaFlagBitsKHR choose_composite_alpha(VkCompositeAlphaFlagsKHR supported) {
    const VkCompositeAlphaFlagBitsKHR choices[] = {
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
    };
    for (u32 i = 0; i < (u32)(sizeof(choices) / sizeof(choices[0])); ++i) {
        if (supported & choices[i]) {
            return choices[i];
        }
    }
    return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
}

static void destroy_swapchain_resources(void) {
    if (!state.device) {
        return;
    }

    if (state.framebuffers) {
        for (u32 i = 0; i < state.swapchain_image_count; ++i) {
            if (state.framebuffers[i]) {
                vkDestroyFramebuffer(state.device, state.framebuffers[i], 0);
            }
        }
    }
    free_array(state.framebuffers);
    state.framebuffers = 0;

    if (state.graphics_pipeline) {
        vkDestroyPipeline(state.device, state.graphics_pipeline, 0);
        state.graphics_pipeline = VK_NULL_HANDLE;
    }
    if (state.pipeline_layout) {
        vkDestroyPipelineLayout(state.device, state.pipeline_layout, 0);
        state.pipeline_layout = VK_NULL_HANDLE;
    }

    if (state.render_pass) {
        vkDestroyRenderPass(state.device, state.render_pass, 0);
        state.render_pass = VK_NULL_HANDLE;
    }

    if (state.depth_images) {
        for (u32 i = 0; i < state.swapchain_image_count; ++i) {
            vulkan_image_destroy(state.device, &state.depth_images[i]);
        }
    }
    free_array(state.depth_images);
    state.depth_images = 0;
    state.depth_format = VK_FORMAT_UNDEFINED;

    if (state.swapchain_image_views) {
        for (u32 i = 0; i < state.swapchain_image_count; ++i) {
            if (state.swapchain_image_views[i]) {
                vkDestroyImageView(state.device, state.swapchain_image_views[i], 0);
            }
        }
    }
    free_array(state.swapchain_image_views);
    free_array(state.image_fences);
    if (state.render_finished) {
        for (u32 i = 0; i < state.swapchain_image_count; ++i) {
            if (state.render_finished[i]) {
                vkDestroySemaphore(state.device, state.render_finished[i], 0);
            }
        }
    }
    free_array(state.render_finished);
    free_array(state.swapchain_images);
    state.swapchain_image_views = 0;
    state.image_fences = 0;
    state.render_finished = 0;
    state.swapchain_images = 0;

    if (state.swapchain) {
        vkDestroySwapchainKHR(state.device, state.swapchain, 0);
        state.swapchain = VK_NULL_HANDLE;
    }
    state.swapchain_image_count = 0;
    state.swapchain_format = VK_FORMAT_UNDEFINED;
    state.swapchain_extent.width = 0;
    state.swapchain_extent.height = 0;
}

static b8 create_swapchain(void) {
    swapchain_support support;
    if (!query_swapchain_support(&support)) {
        return FALSE;
    }
    if (!(support.capabilities.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) {
        EPHERROR("Vulkan surface images cannot be used as color attachments.");
        free_swapchain_support(&support);
        return FALSE;
    }

    VkSurfaceFormatKHR format = choose_surface_format(&support);
    VkPresentModeKHR present_mode = choose_present_mode(&support);
    VkExtent2D extent = choose_extent(&support.capabilities);
    if (extent.width == 0 || extent.height == 0) {
        free_swapchain_support(&support);
        return FALSE;
    }
    u32 image_count = support.capabilities.minImageCount + 1;
    if (support.capabilities.maxImageCount > 0 && image_count > support.capabilities.maxImageCount) {
        image_count = support.capabilities.maxImageCount;
    }

    u32 queue_families[] = {state.graphics_queue_family, state.present_queue_family};
    VkSwapchainCreateInfoKHR create_info = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = state.surface,
        .minImageCount = image_count,
        .imageFormat = format.format,
        .imageColorSpace = format.colorSpace,
        .imageExtent = extent,
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .imageSharingMode = state.graphics_queue_family == state.present_queue_family
            ? VK_SHARING_MODE_EXCLUSIVE
            : VK_SHARING_MODE_CONCURRENT,
        .queueFamilyIndexCount = state.graphics_queue_family == state.present_queue_family ? 0 : 2,
        .pQueueFamilyIndices = state.graphics_queue_family == state.present_queue_family
            ? 0
            : queue_families,
        .preTransform = support.capabilities.currentTransform,
        .compositeAlpha = choose_composite_alpha(support.capabilities.supportedCompositeAlpha),
        .presentMode = present_mode,
        .clipped = VK_TRUE,
        .oldSwapchain = VK_NULL_HANDLE
    };

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkResult result = vkCreateSwapchainKHR(state.device, &create_info, 0, &swapchain);
    free_swapchain_support(&support);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan swapchain creation failed (%d).", (i32)result);
        return FALSE;
    }
    state.swapchain = swapchain;

    result = vkGetSwapchainImagesKHR(state.device, state.swapchain, &image_count, 0);
    if (result != VK_SUCCESS || image_count == 0) {
        EPHERROR("Could not query Vulkan swapchain images (%d).", (i32)result);
        return FALSE;
    }
    state.swapchain_images = allocate_array(image_count, sizeof(*state.swapchain_images));
    if (!state.swapchain_images) {
        EPHERROR("Could not allocate Vulkan swapchain image list.");
        return FALSE;
    }
    result = vkGetSwapchainImagesKHR(
        state.device,
        state.swapchain,
        &image_count,
        state.swapchain_images
    );
    if (result != VK_SUCCESS) {
        EPHERROR("Could not read Vulkan swapchain images (%d).", (i32)result);
        return FALSE;
    }

    state.swapchain_image_count = image_count;
    state.swapchain_format = format.format;
    state.swapchain_extent = extent;
    return TRUE;
}

static b8 create_image_views(void) {
    state.swapchain_image_views = allocate_array(
        state.swapchain_image_count,
        sizeof(*state.swapchain_image_views)
    );
    if (!state.swapchain_image_views) {
        EPHERROR("Could not allocate Vulkan swapchain image views.");
        return FALSE;
    }

    for (u32 i = 0; i < state.swapchain_image_count; ++i) {
        VkImageViewCreateInfo create_info = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = state.swapchain_images[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = state.swapchain_format,
            .components = {
                VK_COMPONENT_SWIZZLE_IDENTITY,
                VK_COMPONENT_SWIZZLE_IDENTITY,
                VK_COMPONENT_SWIZZLE_IDENTITY,
                VK_COMPONENT_SWIZZLE_IDENTITY
            },
            .subresourceRange = {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1
            }
        };
        VkImageView image_view = VK_NULL_HANDLE;
        VkResult result = vkCreateImageView(
            state.device,
            &create_info,
            0,
            &image_view
        );
        if (result != VK_SUCCESS) {
            EPHERROR("Vulkan image view creation failed (%d).", (i32)result);
            return FALSE;
        }
        state.swapchain_image_views[i] = image_view;
    }
    return TRUE;
}

static b8 select_depth_format(void) {
    const VkFormat candidates[] = {
        VK_FORMAT_D32_SFLOAT,
        VK_FORMAT_D32_SFLOAT_S8_UINT,
        VK_FORMAT_D24_UNORM_S8_UINT
    };
    for (u32 i = 0; i < (u32)(sizeof(candidates) / sizeof(candidates[0])); ++i) {
        VkFormatProperties properties;
        vkGetPhysicalDeviceFormatProperties(state.physical_device, candidates[i], &properties);
        if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
            state.depth_format = candidates[i];
            return TRUE;
        }
    }

    EPHERROR("No supported Vulkan depth format is available.");
    return FALSE;
}

static b8 create_depth_resources(void) {
    if (!select_depth_format()) {
        return FALSE;
    }

    state.depth_images = allocate_array(state.swapchain_image_count, sizeof(*state.depth_images));
    if (!state.depth_images) {
        EPHERROR("Could not allocate Vulkan depth image list.");
        return FALSE;
    }

    for (u32 i = 0; i < state.swapchain_image_count; ++i) {
        if (!vulkan_image_create_2d(
                state.physical_device,
                state.device,
                state.swapchain_extent.width,
                state.swapchain_extent.height,
                state.depth_format,
                VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                VK_IMAGE_ASPECT_DEPTH_BIT,
                &state.depth_images[i]
            )) {
            EPHERROR("Vulkan depth image creation failed for swapchain image %u.", i);
            return FALSE;
        }
    }
    return TRUE;
}

static b8 create_render_pass(void) {
    VkAttachmentDescription attachments[] = {
        {
            .format = state.swapchain_format,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
            .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
            .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
        },
        {
            .format = state.depth_format,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
            .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
            .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
            .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
        }
    };
    VkAttachmentReference color_reference = {
        .attachment = 0,
        .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
    };
    VkAttachmentReference depth_reference = {
        .attachment = 1,
        .layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
    };
    VkSubpassDescription subpass = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1,
        .pColorAttachments = &color_reference,
        .pDepthStencilAttachment = &depth_reference
    };
    VkSubpassDependency dependency = {
        .srcSubpass = VK_SUBPASS_EXTERNAL,
        .dstSubpass = 0,
        .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
        .srcAccessMask = 0,
        .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
    };
    VkRenderPassCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = (u32)(sizeof(attachments) / sizeof(attachments[0])),
        .pAttachments = attachments,
        .subpassCount = 1,
        .pSubpasses = &subpass,
        .dependencyCount = 1,
        .pDependencies = &dependency
    };

    VkRenderPass render_pass = VK_NULL_HANDLE;
    VkResult result = vkCreateRenderPass(state.device, &create_info, 0, &render_pass);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan render pass creation failed (%d).", (i32)result);
        return FALSE;
    }
    state.render_pass = render_pass;
    return TRUE;
}

static b8 create_shader_module(const u32* code, u64 code_size, VkShaderModule* module) {
    if (!code || code_size == 0 || code_size % sizeof(u32) != 0 || !module) {
        return FALSE;
    }

    VkShaderModuleCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = (size_t)code_size,
        .pCode = code
    };
    VkShaderModule shader_module = VK_NULL_HANDLE;
    VkResult result = vkCreateShaderModule(state.device, &create_info, 0, &shader_module);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan shader module creation failed (%d).", (i32)result);
        return FALSE;
    }
    *module = shader_module;
    return TRUE;
}

static b8 create_texture_descriptor_layout(void) {
    VkDescriptorSetLayoutBinding sampler_binding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT
    };
    VkDescriptorSetLayoutCreateInfo create_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &sampler_binding
    };
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    VkResult result = vkCreateDescriptorSetLayout(state.device, &create_info, 0, &layout);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan texture descriptor layout creation failed (%d).", (i32)result);
        return FALSE;
    }
    state.texture_descriptor_layout = layout;
    return TRUE;
}

static b8 create_graphics_pipeline(void) {
    VkShaderModule vertex_module = VK_NULL_HANDLE;
    VkShaderModule fragment_module = VK_NULL_HANDLE;
    if (!create_shader_module(
            builtin_vertex_color_vertex_shader,
            builtin_vertex_color_vertex_shader_size,
            &vertex_module
        ) ||
        !create_shader_module(
            builtin_vertex_color_fragment_shader,
            builtin_vertex_color_fragment_shader_size,
            &fragment_module
        )) {
        if (vertex_module) {
            vkDestroyShaderModule(state.device, vertex_module, 0);
        }
        if (fragment_module) {
            vkDestroyShaderModule(state.device, fragment_module, 0);
        }
        return FALSE;
    }

    VkPipelineShaderStageCreateInfo shader_stages[] = {
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = vertex_module,
            .pName = "main"
        },
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = fragment_module,
            .pName = "main"
        }
    };
    VkVertexInputBindingDescription vertex_binding = {
        .binding = 0,
        .stride = (u32)sizeof(renderer_vertex),
        .inputRate = VK_VERTEX_INPUT_RATE_VERTEX
    };
    VkVertexInputAttributeDescription vertex_attributes[] = {
        {
            .location = 0,
            .binding = 0,
            .format = VK_FORMAT_R32G32B32_SFLOAT,
            .offset = (u32)offsetof(renderer_vertex, position)
        },
        {
            .location = 1,
            .binding = 0,
            .format = VK_FORMAT_R32G32B32_SFLOAT,
            .offset = (u32)offsetof(renderer_vertex, color)
        },
        {
            .location = 2,
            .binding = 0,
            .format = VK_FORMAT_R32G32_SFLOAT,
            .offset = (u32)offsetof(renderer_vertex, texture_coordinates)
        }
    };
    VkPipelineVertexInputStateCreateInfo vertex_input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &vertex_binding,
        .vertexAttributeDescriptionCount =
            (u32)(sizeof(vertex_attributes) / sizeof(vertex_attributes[0])),
        .pVertexAttributeDescriptions = vertex_attributes
    };
    VkPipelineInputAssemblyStateCreateInfo input_assembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        .primitiveRestartEnable = VK_FALSE
    };
    VkPipelineViewportStateCreateInfo viewport_state = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1
    };
    VkPipelineRasterizationStateCreateInfo rasterization = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .depthClampEnable = VK_FALSE,
        .rasterizerDiscardEnable = VK_FALSE,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_BACK_BIT,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .depthBiasEnable = VK_FALSE,
        .lineWidth = 1.0f
    };
    VkPipelineMultisampleStateCreateInfo multisampling = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
        .sampleShadingEnable = VK_FALSE
    };
    VkPipelineDepthStencilStateCreateInfo depth_stencil = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        .depthTestEnable = VK_TRUE,
        .depthWriteEnable = VK_TRUE,
        .depthCompareOp = VK_COMPARE_OP_LESS,
        .depthBoundsTestEnable = VK_FALSE,
        .stencilTestEnable = VK_FALSE
    };
    VkPipelineColorBlendAttachmentState color_attachment = {
        .blendEnable = VK_FALSE,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT
    };
    VkPipelineColorBlendStateCreateInfo color_blending = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .logicOpEnable = VK_FALSE,
        .attachmentCount = 1,
        .pAttachments = &color_attachment
    };
    VkDynamicState dynamic_states[] = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };
    VkPipelineDynamicStateCreateInfo dynamic_state = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = (u32)(sizeof(dynamic_states) / sizeof(dynamic_states[0])),
        .pDynamicStates = dynamic_states
    };

    VkPushConstantRange push_constant_range = {
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
        .offset = 0,
        .size = (u32)sizeof(renderer_push_constants)
    };
    VkPipelineLayoutCreateInfo layout_create_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &state.texture_descriptor_layout,
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &push_constant_range
    };
    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VkResult result = vkCreatePipelineLayout(
        state.device,
        &layout_create_info,
        0,
        &pipeline_layout
    );
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan pipeline layout creation failed (%d).", (i32)result);
        vkDestroyShaderModule(state.device, fragment_module, 0);
        vkDestroyShaderModule(state.device, vertex_module, 0);
        return FALSE;
    }

    VkGraphicsPipelineCreateInfo pipeline_create_info = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = (u32)(sizeof(shader_stages) / sizeof(shader_stages[0])),
        .pStages = shader_stages,
        .pVertexInputState = &vertex_input,
        .pInputAssemblyState = &input_assembly,
        .pViewportState = &viewport_state,
        .pRasterizationState = &rasterization,
        .pMultisampleState = &multisampling,
        .pDepthStencilState = &depth_stencil,
        .pColorBlendState = &color_blending,
        .pDynamicState = &dynamic_state,
        .layout = pipeline_layout,
        .renderPass = state.render_pass,
        .subpass = 0
    };
    VkPipeline graphics_pipeline = VK_NULL_HANDLE;
    result = vkCreateGraphicsPipelines(
        state.device,
        VK_NULL_HANDLE,
        1,
        &pipeline_create_info,
        0,
        &graphics_pipeline
    );
    vkDestroyShaderModule(state.device, fragment_module, 0);
    vkDestroyShaderModule(state.device, vertex_module, 0);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan graphics pipeline creation failed (%d).", (i32)result);
        vkDestroyPipelineLayout(state.device, pipeline_layout, 0);
        return FALSE;
    }

    state.pipeline_layout = pipeline_layout;
    state.graphics_pipeline = graphics_pipeline;
    return TRUE;
}

static b8 create_framebuffers(void) {
    state.framebuffers = allocate_array(
        state.swapchain_image_count,
        sizeof(*state.framebuffers)
    );
    if (!state.framebuffers) {
        EPHERROR("Could not allocate Vulkan framebuffer list.");
        return FALSE;
    }

    for (u32 i = 0; i < state.swapchain_image_count; ++i) {
        VkImageView attachments[] = {
            state.swapchain_image_views[i],
            state.depth_images[i].view
        };
        VkFramebufferCreateInfo create_info = {
            .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
            .renderPass = state.render_pass,
            .attachmentCount = (u32)(sizeof(attachments) / sizeof(attachments[0])),
            .pAttachments = attachments,
            .width = state.swapchain_extent.width,
            .height = state.swapchain_extent.height,
            .layers = 1
        };
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        VkResult result = vkCreateFramebuffer(
            state.device,
            &create_info,
            0,
            &framebuffer
        );
        if (result != VK_SUCCESS) {
            EPHERROR("Vulkan framebuffer creation failed (%d).", (i32)result);
            return FALSE;
        }
        state.framebuffers[i] = framebuffer;
    }

    state.image_fences = allocate_array(
        state.swapchain_image_count,
        sizeof(*state.image_fences)
    );
    if (!state.image_fences) {
        EPHERROR("Could not allocate Vulkan per-image fence tracking.");
        return FALSE;
    }

    state.render_finished = allocate_array(
        state.swapchain_image_count,
        sizeof(*state.render_finished)
    );
    if (!state.render_finished) {
        EPHERROR("Could not allocate Vulkan present semaphore list.");
        return FALSE;
    }

    VkSemaphoreCreateInfo semaphore_create_info = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO
    };
    for (u32 i = 0; i < state.swapchain_image_count; ++i) {
        VkSemaphore semaphore = VK_NULL_HANDLE;
        VkResult result = vkCreateSemaphore(
            state.device,
            &semaphore_create_info,
            0,
            &semaphore
        );
        if (result != VK_SUCCESS) {
            EPHERROR("Vulkan present semaphore creation failed (%d).", (i32)result);
            return FALSE;
        }
        state.render_finished[i] = semaphore;
    }
    return TRUE;
}

static b8 create_swapchain_resources(void) {
    if (!create_swapchain() ||
        !create_image_views() ||
        !create_depth_resources() ||
        !create_render_pass() ||
        !create_graphics_pipeline() ||
        !create_framebuffers()) {
        destroy_swapchain_resources();
        return FALSE;
    }
    return TRUE;
}

static b8 create_command_resources(void) {
    VkCommandPoolCreateInfo pool_create_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = state.graphics_queue_family
    };
    VkCommandPool command_pool = VK_NULL_HANDLE;
    VkResult result = vkCreateCommandPool(
        state.device,
        &pool_create_info,
        0,
        &command_pool
    );
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan command pool creation failed (%d).", (i32)result);
        return FALSE;
    }
    state.command_pool = command_pool;

    VkCommandBufferAllocateInfo allocate_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = state.command_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = FRAMES_IN_FLIGHT
    };
    result = vkAllocateCommandBuffers(state.device, &allocate_info, state.command_buffers);
    if (result != VK_SUCCESS) {
        platform_zero_memory(state.command_buffers, sizeof(state.command_buffers));
        EPHERROR("Vulkan command buffer allocation failed (%d).", (i32)result);
        return FALSE;
    }
    return TRUE;
}

static b8 create_geometry_buffers(void) {
    if (!vulkan_buffer_upload(
            state.physical_device,
            state.device,
            state.command_pool,
            state.graphics_queue,
            cube_vertices,
            sizeof(cube_vertices),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            &state.vertex_buffer
        )) {
        EPHERROR("Vulkan vertex buffer upload failed.");
        return FALSE;
    }

    if (!vulkan_buffer_upload(
            state.physical_device,
            state.device,
            state.command_pool,
            state.graphics_queue,
            cube_indices,
            sizeof(cube_indices),
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            &state.index_buffer
        )) {
        EPHERROR("Vulkan index buffer upload failed.");
        vulkan_buffer_destroy(state.device, &state.vertex_buffer);
        return FALSE;
    }

    state.index_count = (u32)(sizeof(cube_indices) / sizeof(cube_indices[0]));
    return TRUE;
}

static b8 create_checker_texture(void) {
    enum {
        TEXTURE_WIDTH = 64,
        TEXTURE_HEIGHT = 64,
        TEXTURE_CHANNELS = 4,
        CHECKER_SIZE = 8
    };
    u64 pixel_data_size = TEXTURE_WIDTH * TEXTURE_HEIGHT * TEXTURE_CHANNELS;
    u8* pixels = platform_allocate(pixel_data_size, FALSE);
    if (!pixels) {
        EPHERROR("Could not allocate checker texture pixels.");
        return FALSE;
    }

    for (u32 y = 0; y < TEXTURE_HEIGHT; ++y) {
        for (u32 x = 0; x < TEXTURE_WIDTH; ++x) {
            b8 alternate = ((x / CHECKER_SIZE) + (y / CHECKER_SIZE)) % 2U != 0;
            u64 offset = ((u64)y * TEXTURE_WIDTH + x) * TEXTURE_CHANNELS;
            pixels[offset + 0] = alternate ? 24 : 240;
            pixels[offset + 1] = alternate ? 110 : 240;
            pixels[offset + 2] = alternate ? 220 : 240;
            pixels[offset + 3] = 255;
        }
    }

    b8 result = vulkan_texture_create_rgba8(
        state.physical_device,
        state.device,
        state.command_pool,
        state.graphics_queue,
        TEXTURE_WIDTH,
        TEXTURE_HEIGHT,
        pixels,
        &state.checker_texture
    );
    platform_free(pixels, FALSE);
    if (!result) {
        EPHERROR("Vulkan checker texture creation failed.");
        return FALSE;
    }
    return TRUE;
}

static b8 create_texture_descriptors(void) {
    VkDescriptorPoolSize pool_size = {
        .type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1
    };
    VkDescriptorPoolCreateInfo pool_create_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = 1,
        .pPoolSizes = &pool_size
    };
    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
    VkResult result = vkCreateDescriptorPool(
        state.device,
        &pool_create_info,
        0,
        &descriptor_pool
    );
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan texture descriptor pool creation failed (%d).", (i32)result);
        return FALSE;
    }
    state.descriptor_pool = descriptor_pool;

    VkDescriptorSetAllocateInfo allocation_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = state.descriptor_pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &state.texture_descriptor_layout
    };
    VkDescriptorSet descriptor_set = VK_NULL_HANDLE;
    result = vkAllocateDescriptorSets(state.device, &allocation_info, &descriptor_set);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan texture descriptor allocation failed (%d).", (i32)result);
        return FALSE;
    }
    state.texture_descriptor_set = descriptor_set;

    VkDescriptorImageInfo image_info = {
        .sampler = state.checker_texture.sampler,
        .imageView = state.checker_texture.image.view,
        .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    };
    VkWriteDescriptorSet descriptor_write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = state.texture_descriptor_set,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = &image_info
    };
    vkUpdateDescriptorSets(state.device, 1, &descriptor_write, 0, 0);
    return TRUE;
}

static b8 create_sync_resources(void) {
    VkSemaphoreCreateInfo semaphore_create_info = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO
    };
    VkFenceCreateInfo fence_create_info = {
        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
        .flags = VK_FENCE_CREATE_SIGNALED_BIT
    };

    for (u32 i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        VkSemaphore image_available = VK_NULL_HANDLE;
        VkResult result = vkCreateSemaphore(
            state.device,
            &semaphore_create_info,
            0,
            &image_available
        );
        if (result != VK_SUCCESS) {
            EPHERROR("Vulkan frame semaphore creation failed (%d).", (i32)result);
            return FALSE;
        }

        VkFence in_flight = VK_NULL_HANDLE;
        result = vkCreateFence(
            state.device,
            &fence_create_info,
            0,
            &in_flight
        );
        if (result != VK_SUCCESS) {
            vkDestroySemaphore(state.device, image_available, 0);
            EPHERROR("Vulkan frame fence creation failed (%d).", (i32)result);
            return FALSE;
        }
        state.image_available[i] = image_available;
        state.in_flight[i] = in_flight;
    }
    return TRUE;
}

static b8 recreate_swapchain(void) {
    u32 width = state.width;
    u32 height = state.height;
    if (!platform_get_window_size(state.platform, &width, &height)) {
        EPHERROR("Could not query window size for Vulkan swapchain recreation.");
        return FALSE;
    }
    state.width = width;
    state.height = height;
    if (width == 0 || height == 0) {
        return TRUE;
    }

    VkResult result = vkDeviceWaitIdle(state.device);
    if (result != VK_SUCCESS) {
        EPHERROR("Could not idle Vulkan device for swapchain recreation (%d).", (i32)result);
        return FALSE;
    }

    VkSurfaceCapabilitiesKHR capabilities;
    result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
        state.physical_device,
        state.surface,
        &capabilities
    );
    if (result != VK_SUCCESS) {
        EPHERROR("Could not query Vulkan surface during resize (%d).", (i32)result);
        return FALSE;
    }
    if (capabilities.currentExtent.width == 0 || capabilities.currentExtent.height == 0) {
        return TRUE;
    }
    for (u32 i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        result = vkResetCommandBuffer(state.command_buffers[i], 0);
        if (result != VK_SUCCESS) {
            EPHERROR("Could not reset Vulkan command buffer for resize (%d).", (i32)result);
            return FALSE;
        }
    }

    destroy_swapchain_resources();
    if (!create_swapchain_resources()) {
        return FALSE;
    }
    state.framebuffer_resized = FALSE;
    return TRUE;
}

static b8 record_command_buffer(VkCommandBuffer command_buffer, u32 image_index) {
    VkCommandBufferBeginInfo begin_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
    };
    VkResult result = vkBeginCommandBuffer(command_buffer, &begin_info);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan command buffer begin failed (%d).", (i32)result);
        return FALSE;
    }

    VkClearValue clear_values[] = {
        {.color = {{0.025f, 0.04f, 0.07f, 1.0f}}},
        {.depthStencil = {1.0f, 0}}
    };
    VkRenderPassBeginInfo render_pass_info = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = state.render_pass,
        .framebuffer = state.framebuffers[image_index],
        .renderArea = {
            .offset = {0, 0},
            .extent = state.swapchain_extent
        },
        .clearValueCount = (u32)(sizeof(clear_values) / sizeof(clear_values[0])),
        .pClearValues = clear_values
    };
    vkCmdBeginRenderPass(command_buffer, &render_pass_info, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, state.graphics_pipeline);
    vkCmdBindDescriptorSets(
        command_buffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        state.pipeline_layout,
        0,
        1,
        &state.texture_descriptor_set,
        0,
        0
    );

    renderer_push_constants push_constants = {
        .camera_position = {
            state.camera_position[0],
            state.camera_position[1],
            state.camera_position[2],
            0.0f
        },
        .camera_state = {
            state.camera_yaw,
            state.camera_pitch,
            (f32)state.swapchain_extent.width / (f32)state.swapchain_extent.height,
            (f32)(platform_get_absolute_time() - state.animation_start_time) * 0.7f
        }
    };
    vkCmdPushConstants(
        command_buffer,
        state.pipeline_layout,
        VK_SHADER_STAGE_VERTEX_BIT,
        0,
        (u32)sizeof(push_constants),
        &push_constants
    );

    VkViewport viewport = {
        .x = 0.0f,
        .y = 0.0f,
        .width = (f32)state.swapchain_extent.width,
        .height = (f32)state.swapchain_extent.height,
        .minDepth = 0.0f,
        .maxDepth = 1.0f
    };
    VkRect2D scissor = {
        .offset = {0, 0},
        .extent = state.swapchain_extent
    };
    vkCmdSetViewport(command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(command_buffer, 0, 1, &scissor);
    VkDeviceSize vertex_offset = 0;
    vkCmdBindVertexBuffers(command_buffer, 0, 1, &state.vertex_buffer.handle, &vertex_offset);
    vkCmdBindIndexBuffer(command_buffer, state.index_buffer.handle, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(command_buffer, state.index_count, 1, 0, 0, 0);
    vkCmdEndRenderPass(command_buffer);

    result = vkEndCommandBuffer(command_buffer);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan command buffer end failed (%d).", (i32)result);
        return FALSE;
    }
    return TRUE;
}

b8 renderer_initialize(const char* application_name, platform_state* platform) {
    if (state.initialized || state.instance) {
        EPHERROR("Renderer is already initialized.");
        return FALSE;
    }
    if (!application_name || !platform || !platform->internal_state) {
        EPHERROR("Renderer initialization requires an application name and active platform.");
        return FALSE;
    }

    platform_zero_memory(&state, sizeof(state));
    state.platform = platform;
    state.graphics_queue_family = INVALID_QUEUE_FAMILY;
    state.present_queue_family = INVALID_QUEUE_FAMILY;
    if (!platform_get_window_size(platform, &state.width, &state.height) ||
        state.width == 0 || state.height == 0) {
        EPHERROR("Renderer initialization requires a non-zero window size.");
        renderer_shutdown();
        return FALSE;
    }

    if (!create_instance(application_name) ||
        !create_surface() ||
        !select_physical_device() ||
        !create_logical_device() ||
        !create_texture_descriptor_layout() ||
        !create_swapchain_resources() ||
        !create_command_resources() ||
        !create_geometry_buffers() ||
        !create_checker_texture() ||
        !create_texture_descriptors() ||
        !create_sync_resources()) {
        EPHERROR("Vulkan renderer initialization failed.");
        renderer_shutdown();
        return FALSE;
    }

    state.animation_start_time = platform_get_absolute_time();
    state.initialized = TRUE;
    EPHINFO("Vulkan 1.0 renderer initialized.");
    return TRUE;
}

void renderer_shutdown(void) {
    if (state.device) {
        VkResult result = vkDeviceWaitIdle(state.device);
        if (result != VK_SUCCESS) {
            EPHWARN("Vulkan device did not idle during shutdown (%d).", (i32)result);
        }

        for (u32 i = 0; i < FRAMES_IN_FLIGHT; ++i) {
            if (state.in_flight[i]) {
                vkDestroyFence(state.device, state.in_flight[i], 0);
            }
            if (state.image_available[i]) {
                vkDestroySemaphore(state.device, state.image_available[i], 0);
            }
        }

        if (state.descriptor_pool) {
            vkDestroyDescriptorPool(state.device, state.descriptor_pool, 0);
            state.descriptor_pool = VK_NULL_HANDLE;
            state.texture_descriptor_set = VK_NULL_HANDLE;
        }
        vulkan_texture_destroy(state.device, &state.checker_texture);

        vulkan_buffer_destroy(state.device, &state.index_buffer);
        vulkan_buffer_destroy(state.device, &state.vertex_buffer);
        state.index_count = 0;

        if (state.command_pool && state.command_buffers[0]) {
            vkFreeCommandBuffers(
                state.device,
                state.command_pool,
                FRAMES_IN_FLIGHT,
                state.command_buffers
            );
        }
        if (state.command_pool) {
            vkDestroyCommandPool(state.device, state.command_pool, 0);
        }

        destroy_swapchain_resources();
        if (state.texture_descriptor_layout) {
            vkDestroyDescriptorSetLayout(state.device, state.texture_descriptor_layout, 0);
            state.texture_descriptor_layout = VK_NULL_HANDLE;
        }
        vkDestroyDevice(state.device, 0);
    }

    if (state.surface && state.instance) {
        vkDestroySurfaceKHR(state.instance, state.surface, 0);
    }
#if defined(_DEBUG)
    if (state.instance) {
        destroy_debug_messenger();
    }
#endif
    if (state.instance) {
        vkDestroyInstance(state.instance, 0);
    }
    platform_zero_memory(&state, sizeof(state));
}

b8 renderer_draw_frame(void) {
    if (!state.initialized || !state.device || !state.swapchain) {
        EPHERROR("Renderer draw requested before initialization.");
        return FALSE;
    }
    if (state.width == 0 || state.height == 0) {
        return TRUE;
    }
    if (state.framebuffer_resized && !recreate_swapchain()) {
        return FALSE;
    }
    if (state.width == 0 || state.height == 0) {
        return TRUE;
    }

    u32 frame = state.current_frame;
    VkResult result = vkWaitForFences(
        state.device,
        1,
        &state.in_flight[frame],
        VK_TRUE,
        ~(u64)0
    );
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan frame fence wait failed (%d).", (i32)result);
        return FALSE;
    }

    u32 image_index = 0;
    result = vkAcquireNextImageKHR(
        state.device,
        state.swapchain,
        100000000,
        state.image_available[frame],
        VK_NULL_HANDLE,
        &image_index
    );
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        return recreate_swapchain();
    }
    if (result == VK_TIMEOUT || result == VK_NOT_READY) {
        return TRUE;
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        EPHERROR("Vulkan swapchain image acquisition failed (%d).", (i32)result);
        return FALSE;
    }
    b8 acquired_suboptimal = result == VK_SUBOPTIMAL_KHR;

    if (state.image_fences[image_index]) {
        result = vkWaitForFences(
            state.device,
            1,
            &state.image_fences[image_index],
            VK_TRUE,
            ~(u64)0
        );
        if (result != VK_SUCCESS) {
            EPHERROR("Vulkan swapchain image fence wait failed (%d).", (i32)result);
            return FALSE;
        }
    }

    result = vkResetCommandBuffer(state.command_buffers[frame], 0);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan command buffer reset failed (%d).", (i32)result);
        return FALSE;
    }
    if (!record_command_buffer(state.command_buffers[frame], image_index)) {
        return FALSE;
    }

    result = vkResetFences(state.device, 1, &state.in_flight[frame]);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan frame fence reset failed (%d).", (i32)result);
        return FALSE;
    }
    state.image_fences[image_index] = state.in_flight[frame];

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit_info = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &state.image_available[frame],
        .pWaitDstStageMask = &wait_stage,
        .commandBufferCount = 1,
        .pCommandBuffers = &state.command_buffers[frame],
        .signalSemaphoreCount = 1,
        .pSignalSemaphores = &state.render_finished[image_index]
    };
    result = vkQueueSubmit(state.graphics_queue, 1, &submit_info, state.in_flight[frame]);
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan queue submission failed (%d).", (i32)result);
        return FALSE;
    }

    VkPresentInfoKHR present_info = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &state.render_finished[image_index],
        .swapchainCount = 1,
        .pSwapchains = &state.swapchain,
        .pImageIndices = &image_index
    };
    result = vkQueuePresentKHR(state.present_queue, &present_info);
    state.current_frame = (state.current_frame + 1) % FRAMES_IN_FLIGHT;

    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR ||
        acquired_suboptimal || state.framebuffer_resized) {
        return recreate_swapchain();
    }
    if (result != VK_SUCCESS) {
        EPHERROR("Vulkan presentation failed (%d).", (i32)result);
        return FALSE;
    }
    return TRUE;
}

void renderer_on_resize(u32 width, u32 height) {
    state.width = width;
    state.height = height;
    state.framebuffer_resized = TRUE;
}

EPHAPI void renderer_set_camera(f32 x, f32 y, f32 z, f32 yaw, f32 pitch) {
    state.camera_position[0] = x;
    state.camera_position[1] = y;
    state.camera_position[2] = z;
    state.camera_yaw = yaw;
    state.camera_pitch = pitch;
}
