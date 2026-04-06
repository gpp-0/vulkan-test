#pragma once
#include "vulkan/vulkan_core.h"
#include <cstdint>
#include <optional>
#define VK_USE_PLATFORM_WIN32_KHR
#define VULKAN_HPP_HANDLE_ERROR_OUT_OF_DATE_AS_SUCCESS
#include <vulkan/vulkan.hpp>
#include <windows.h>

struct QueueFamilyIndices {
  std::optional<uint32_t> graphicsQueueIndex;
  std::optional<uint32_t> presentQueueIndex;
  bool isValid() {
    return graphicsQueueIndex.has_value() && presentQueueIndex.has_value();
  }
};

struct SwapchainDetails {
  VkSurfaceCapabilitiesKHR capabilities;
  std::vector<VkSurfaceFormatKHR> formats;
  std::vector<VkPresentModeKHR> presentModes;
};

struct VkContext {
  int width, height;
  bool isResizing = false;
  HWND hwnd;
  HINSTANCE hInstance;
  VkInstance instance{VK_NULL_HANDLE};
  const std::vector<const char *> layers;
  const std::vector<const char *> extensions;
  const std::vector<const char *> deviceExtensions;
  VkDebugUtilsMessengerEXT debugCallback;
  VkSurfaceKHR surface;
  VkDevice device;
  QueueFamilyIndices indices;
  VkPhysicalDevice physicalDevice;
  VkPhysicalDeviceProperties physicalDeviceProperties;
  VkQueue graphicsQueue;
  VkQueue presentQueue;
  VkSwapchainKHR swapchain;
  SwapchainDetails swapchainDetails;
  std::vector<VkImage> swapchainImages;
  VkSurfaceFormatKHR surfaceFormat;
  VkExtent2D swapchainExtent;
  std::vector<VkImageView> swapchainImageViews;
  VkPipelineLayout pipelineLayout;
  VkPipeline pipeline;
  VkCommandPool commandPool;
  std::vector<VkCommandBuffer> commandBuffers;
  std::vector<VkSemaphore> presentSemaphores;
  std::vector<VkSemaphore> renderSemaphores;
  std::vector<VkFence> drawFences;
  uint32_t frameIndex = 0;
  bool framebufferResized = false;
};
extern VkContext vkContext;

void assertOrThrow(bool ok, const std::string &error);
void initialize(VkContext &context);
void checkLayers(const VkContext &context);
void checkExtensions(const VkContext &context);
void loop(VkContext &context);
void drawFrame(VkContext &context);
void cleanup(const VkContext &context);

VkShaderModule createShaderModule(VkDevice device,
                                  const std::vector<char> &code);
void createGraphicsPipeline(VkContext &context);
void createCommandPool(VkContext &context);
void createCommandBuffers(VkContext &context);
void recordCommandBuffer(const VkContext &context, uint32_t imageIndex);
void createSyncObjects(VkContext &context);

VkDebugUtilsMessengerCreateInfoEXT
createDebugCallbackInfo(PFN_vkDebugUtilsMessengerCallbackEXT callback);
void createInstance(
    VkContext &context,
    const VkDebugUtilsMessengerCreateInfoEXT &callbackCreateInfo);
void createDebugCallback(
    VkContext &context,
    const VkDebugUtilsMessengerCreateInfoEXT &callbackCreateInfo);
void createSurface(VkContext &context);
void createSwapchain(VkContext &context, VkSwapchainKHR oldSwapchain = nullptr);
void recreateSwapchain(VkContext &context);
void createImageViews(VkContext &context);

QueueFamilyIndices findQueueFamilies(VkSurfaceKHR surface,
                                     VkPhysicalDevice device);
SwapchainDetails findSwapchainDetails(VkPhysicalDevice physicalDevice,
                                      VkSurfaceKHR surface);
VkSurfaceFormatKHR chooseSwapSurfaceFormat(
    const std::vector<VkSurfaceFormatKHR> &availableFormats);
VkPresentModeKHR chooseSwapPresentMode(
    const std::vector<VkPresentModeKHR> &availablePresentModes);
VkExtent2D chooseSwapExtent(const VkContext &context,
                            const VkSurfaceCapabilitiesKHR &capabilities);
bool checkDeviceExtensionSupport(
    const std::vector<const char *> deviceExtensions, VkPhysicalDevice device);
bool isDeviceSuitable(VkContext &context, VkPhysicalDevice device);
void findPhysicalDevice(VkContext &context);
void findQueueFamilies(VkContext &context, VkPhysicalDevice device);
void createDevice(VkContext &context);

void transitionImageLayout(const VkContext &context, uint32_t imageIndex,
                           VkImageLayout oldLayout, VkImageLayout newLayout,
                           VkAccessFlags2 srcAccessMask,
                           VkAccessFlags2 dstAccessMask,
                           VkPipelineStageFlags2 srcStageMask,
                           VkPipelineStageFlags2 dstStageMask);
VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
    VkDebugUtilsMessageTypeFlagsEXT messageType,
    const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData, void *pUserData);
void framebufferResizeCallback(VkContext &context, int width, int height);
void loadExtensions(const VkContext &context);

extern PFN_vkCreateDebugUtilsMessengerEXT CreateDebugUtilsMessengerEXT;
extern PFN_vkDestroyDebugUtilsMessengerEXT DestroyDebugUtilsMessengerEXT;
extern PFN_vkCreateWin32SurfaceKHR CreateWin32SurfaceKHR;