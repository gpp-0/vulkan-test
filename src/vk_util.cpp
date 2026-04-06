#include "vk_util.hpp"
#include "util.hpp"
#include "vulkan/vulkan_core.h"
#include <cstddef>
#include <print>
#include <set>
#include <synchapi.h>
#include <winuser.h>

#ifdef NDEBUG
constexpr bool enableValidationLayers = false;
#else
constexpr bool enableValidationLayers = true;
#endif

const std::string shaderPath = "shaders/shader.spv";
constexpr int MAX_FRAMES_IN_FLIGHT = 2;

VkContext vkContext{
    .width = 800,
    .height = 600,
    .layers = [] -> std::vector<const char *> {
      if (enableValidationLayers) {
        return {"VK_LAYER_KHRONOS_validation"};
      }
      return {};
    }(),
    .extensions{
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
        VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
    },
    .deviceExtensions{
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME,
        VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME,
        VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME,
        VK_EXT_EXTENDED_DYNAMIC_STATE_EXTENSION_NAME,
    },
};

void assertOrThrow(bool ok, const std::string &error) {
  if (!ok) {
    std::throw_with_nested(
        std::runtime_error(std::format("(ERROR) {0}", error)));
  }
}

void initialize(VkContext &context) {
  checkLayers(context);
  checkExtensions(context);

  VkDebugUtilsMessengerCreateInfoEXT callbackCreateInfo =
      createDebugCallbackInfo(&debugCallback);

  createInstance(context, callbackCreateInfo);
  loadExtensions(context);
  createDebugCallback(context, callbackCreateInfo);
  createSurface(context);
  findPhysicalDevice(context);
  createDevice(context);
  createSwapchain(context);
  createImageViews(context);
  createGraphicsPipeline(context);
  createCommandPool(context);
  createCommandBuffers(context);
  createSyncObjects(context);
  std::println("Initialization complete");
}

void drawFrame(VkContext &context) {
  VkResult result = vkWaitForFences(context.device, 1,
                                    &context.drawFences[context.frameIndex],
                                    VK_TRUE, UINT64_MAX);
  assertOrThrow(result == VK_SUCCESS, "Failed to wait for fence");

  uint32_t imageIndex;
  result = vkAcquireNextImageKHR(context.device, context.swapchain, UINT64_MAX,
                                 context.presentSemaphores[context.frameIndex],
                                 nullptr, &imageIndex);
  if (result == VK_ERROR_OUT_OF_DATE_KHR) {
    recreateSwapchain(context);
    return;
  }
  if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
    assertOrThrow(result == VK_TIMEOUT || result == VK_NOT_READY,
                  "Failed to acquire swapchain image");
    std::throw_with_nested(std::runtime_error("(ERROR) Acquire image timeout"));
  }

  vkResetFences(context.device, 1, &context.drawFences[context.frameIndex]);
  vkResetCommandBuffer(context.commandBuffers[context.frameIndex], 0);
  recordCommandBuffer(context, imageIndex);
  VkPipelineStageFlags waitDestinationStageMask =
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  VkSubmitInfo submitInfo{
      .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
      .waitSemaphoreCount = 1,
      .pWaitSemaphores = &context.presentSemaphores[context.frameIndex],
      .pWaitDstStageMask = &waitDestinationStageMask,
      .commandBufferCount = 1,
      .pCommandBuffers = &context.commandBuffers[context.frameIndex],
      .signalSemaphoreCount = 1,
      .pSignalSemaphores = &context.renderSemaphores[imageIndex],
  };
  vkQueueSubmit(context.graphicsQueue, 1, &submitInfo,
                context.drawFences[context.frameIndex]);

  VkPresentInfoKHR presentInfo{
      .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
      .waitSemaphoreCount = 1,
      .pWaitSemaphores = &context.renderSemaphores[imageIndex],
      .swapchainCount = 1,
      .pSwapchains = &context.swapchain,
      .pImageIndices = &imageIndex,
  };
  result = vkQueuePresentKHR(context.graphicsQueue, &presentInfo);
  if (result == VK_SUBOPTIMAL_KHR || result == VK_ERROR_OUT_OF_DATE_KHR ||
      context.framebufferResized) {
    context.framebufferResized = false;
    recreateSwapchain(context);
  } else {
    assertOrThrow(result == VK_SUCCESS, "Failed to present queue");
  }
  context.frameIndex = (context.frameIndex + 1) % MAX_FRAMES_IN_FLIGHT;
}

void recordCommandBuffer(const VkContext &context, uint32_t imageIndex) {
  VkCommandBuffer currentCommandBuffer =
      context.commandBuffers[context.frameIndex];
  VkCommandBufferBeginInfo beginInfo{
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
  };
  VkResult result = vkBeginCommandBuffer(currentCommandBuffer, &beginInfo);
  assertOrThrow(result == VK_SUCCESS, "Failed to begin buffer");

  transitionImageLayout(context, imageIndex, VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, {},
                        VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);

  VkClearValue clearColor{
      .color{{0.0f, 0.0f, 0.0f, 1.0f}},
  };
  VkRenderingAttachmentInfo attachmentInfo{
      .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
      .imageView = context.swapchainImageViews[imageIndex],
      .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
      .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
      .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
      .clearValue = clearColor,
  };
  VkRenderingInfo renderingInfo{
      .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
      .renderArea{
          .offset{0, 0},
          .extent = context.swapchainExtent,
      },
      .layerCount = 1,
      .colorAttachmentCount = 1,
      .pColorAttachments = &attachmentInfo,
  };

  vkCmdBeginRendering(currentCommandBuffer, &renderingInfo);
  vkCmdBindPipeline(currentCommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    context.pipeline);

  std::vector<VkViewport> viewports{{
      .x = 0.0f,
      .y = 0.0f,
      .width = static_cast<float>(context.swapchainExtent.width),
      .height = static_cast<float>(context.swapchainExtent.height),
      .minDepth = 0.0f,
      .maxDepth = 1.0f,
  }};
  vkCmdSetViewport(currentCommandBuffer, 0, viewports.size(), viewports.data());
  std::vector<VkRect2D> scissors{{
      .offset = {0, 0},
      .extent = context.swapchainExtent,
  }};
  vkCmdSetScissor(currentCommandBuffer, 0, scissors.size(), scissors.data());

  vkCmdDraw(currentCommandBuffer, 3, 1, 0, 0);

  vkCmdEndRendering(currentCommandBuffer);

  transitionImageLayout(
      context, imageIndex, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
      VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
      {}, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
      VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT);

  result = vkEndCommandBuffer(currentCommandBuffer);
  assertOrThrow(result == VK_SUCCESS, "Failed to execute rendering commands");
}

void transitionImageLayout(const VkContext &context, uint32_t imageIndex,
                           VkImageLayout oldLayout, VkImageLayout newLayout,
                           VkAccessFlags2 srcAccessMask,
                           VkAccessFlags2 dstAccessMask,
                           VkPipelineStageFlags2 srcStageMask,
                           VkPipelineStageFlags2 dstStageMask) {
  VkImageMemoryBarrier2 barrier{
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
      .srcStageMask = srcStageMask,
      .srcAccessMask = srcAccessMask,
      .dstStageMask = dstStageMask,
      .dstAccessMask = dstAccessMask,
      .oldLayout = oldLayout,
      .newLayout = newLayout,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .image = context.swapchainImages[imageIndex],
      .subresourceRange{
          .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
          .baseMipLevel = 0,
          .levelCount = 1,
          .baseArrayLayer = 0,
          .layerCount = 1,
      },
  };
  VkDependencyInfo dependencyInfo{
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
      .dependencyFlags{},
      .imageMemoryBarrierCount = 1,
      .pImageMemoryBarriers = &barrier,
  };
  vkCmdPipelineBarrier2(context.commandBuffers[context.frameIndex],
                        &dependencyInfo);
}

void createSyncObjects(VkContext &context) {
  assertOrThrow(context.presentSemaphores.empty() &&
                    context.renderSemaphores.empty() &&
                    context.drawFences.empty(),
                "Sync object already initialized");

  context.renderSemaphores.resize(context.swapchainImages.size());
  context.presentSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
  context.drawFences.resize(MAX_FRAMES_IN_FLIGHT);

  VkSemaphoreCreateInfo semaphoreInfo{
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
  };
  VkFenceCreateInfo fenceInfo{
      .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
      .flags = VK_FENCE_CREATE_SIGNALED_BIT,
  };
  VkResult result;
  for (size_t i = 0; i < context.swapchainImages.size(); ++i) {
    result = vkCreateSemaphore(context.device, &semaphoreInfo, nullptr,
                               &context.renderSemaphores[i]);
    assertOrThrow(result == VK_SUCCESS, "Failed to create semaphore");
  }
  for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
    result = vkCreateSemaphore(context.device, &semaphoreInfo, nullptr,
                               &context.presentSemaphores[i]);
    assertOrThrow(result == VK_SUCCESS, "Failed to create semaphore");
    result = vkCreateFence(context.device, &fenceInfo, nullptr,
                           &context.drawFences[i]);
    assertOrThrow(result == VK_SUCCESS, "Failed to create fence");
  }
}

void createCommandPool(VkContext &context) {
  VkCommandPoolCreateInfo poolInfo{
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
      .queueFamilyIndex = context.indices.graphicsQueueIndex.value(),
  };
  VkResult result = vkCreateCommandPool(context.device, &poolInfo, nullptr,
                                        &context.commandPool);
  assertOrThrow(result == VK_SUCCESS, "Failed to create command pool");
}

void createCommandBuffers(VkContext &context) {
  VkCommandBufferAllocateInfo allocInfo{
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = context.commandPool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = MAX_FRAMES_IN_FLIGHT,
  };
  std::vector<VkCommandBuffer> buffers(allocInfo.commandBufferCount);
  VkResult result =
      vkAllocateCommandBuffers(context.device, &allocInfo, buffers.data());
  assertOrThrow(result == VK_SUCCESS, "Failed to allocate command buffers");
  context.commandBuffers = std::move(buffers);
}

void createGraphicsPipeline(VkContext &context) {
  std::vector<char> shaderCode = readFile(shaderPath);
  VkShaderModule shader = createShaderModule(context.device, shaderCode);

  VkPipelineShaderStageCreateInfo vertShaderStageInfo{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
      .stage = VK_SHADER_STAGE_VERTEX_BIT,
      .module = shader,
      .pName = "vertMain",
  };

  VkPipelineShaderStageCreateInfo fragShaderStageInfo{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
      .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
      .module = shader,
      .pName = "fragMain",
  };

  VkPipelineShaderStageCreateInfo shaderStages[]{
      vertShaderStageInfo,
      fragShaderStageInfo,
  };

  VkPipelineVertexInputStateCreateInfo vertexInputInfo{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
      .vertexBindingDescriptionCount = 0,
      .vertexAttributeDescriptionCount = 0,
  };

  VkPipelineInputAssemblyStateCreateInfo inputAssembly{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
      .primitiveRestartEnable = VK_FALSE,
  };

  VkPipelineViewportStateCreateInfo viewportState{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .viewportCount = 1,
      .scissorCount = 1,
  };

  VkPipelineRasterizationStateCreateInfo rasterizer{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
      .depthClampEnable = VK_FALSE,
      .rasterizerDiscardEnable = VK_FALSE,
      .polygonMode = VK_POLYGON_MODE_FILL,
      .cullMode = VK_CULL_MODE_BACK_BIT,
      .frontFace = VK_FRONT_FACE_CLOCKWISE,
      .depthBiasEnable = VK_FALSE,
      .lineWidth = 1.0f,
  };

  VkPipelineMultisampleStateCreateInfo multisampling{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
      .sampleShadingEnable = VK_FALSE,
  };

  VkPipelineColorBlendAttachmentState colorBlendAttachment{
      .blendEnable = VK_FALSE,
      .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
  };

  VkPipelineColorBlendStateCreateInfo colorBlending{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .logicOpEnable = VK_FALSE,
      .attachmentCount = 1,
      .pAttachments = &colorBlendAttachment,
  };

  std::vector<VkDynamicState> dynamicStates{
      VK_DYNAMIC_STATE_VIEWPORT,
      VK_DYNAMIC_STATE_SCISSOR,
  };

  VkPipelineDynamicStateCreateInfo dynamicState{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
      .dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()),
      .pDynamicStates = dynamicStates.data(),
  };

  VkPipelineLayoutCreateInfo pipelineLayoutInfo{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .setLayoutCount = 0,
      .pushConstantRangeCount = 0,
  };

  VkResult result = vkCreatePipelineLayout(context.device, &pipelineLayoutInfo,
                                           nullptr, &context.pipelineLayout);
  assertOrThrow(result == VK_SUCCESS, "Failed to create pipeline layout");

  VkPipelineRenderingCreateInfo rendering{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
      .colorAttachmentCount = 1,
      .pColorAttachmentFormats = &context.surfaceFormat.format,
  };

  VkGraphicsPipelineCreateInfo pipelineInfo{
      .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
      .pNext = &rendering,
      .stageCount = 2,
      .pStages = shaderStages,
      .pVertexInputState = &vertexInputInfo,
      .pInputAssemblyState = &inputAssembly,
      .pViewportState = &viewportState,
      .pRasterizationState = &rasterizer,
      .pMultisampleState = &multisampling,
      .pColorBlendState = &colorBlending,
      .pDynamicState = &dynamicState,
      .layout = context.pipelineLayout,
      .renderPass = nullptr,
  };

  result = vkCreateGraphicsPipelines(context.device, VK_NULL_HANDLE, 1,
                                     &pipelineInfo, nullptr, &context.pipeline);
  assertOrThrow(result == VK_SUCCESS, "Failed to create pipeline");

  vkDestroyShaderModule(context.device, shader, nullptr);
}

VkShaderModule createShaderModule(VkDevice device,
                                  const std::vector<char> &code) {
  VkShaderModuleCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
      .codeSize = code.size(),
      .pCode = reinterpret_cast<const uint32_t *>(code.data()),
  };
  VkShaderModule shaderModule;
  VkResult result =
      vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule);
  assertOrThrow(result == VK_SUCCESS, "Failed to create shader module");
  return shaderModule;
}

void createDevice(VkContext &context) {
  std::vector<VkDeviceQueueCreateInfo> queueCreateInfos{};
  std::set<uint32_t> queueFamilies{
      context.indices.graphicsQueueIndex.value(),
      context.indices.presentQueueIndex.value(),
  };
  float queuePriorities[]{1.0f};
  for (uint32_t queueFamily : queueFamilies) {
    VkDeviceQueueCreateInfo queueCreateInfo{};
    queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueCreateInfo.queueFamilyIndex = queueFamily;
    queueCreateInfo.queueCount = 1;
    queueCreateInfo.pQueuePriorities = queuePriorities;
    queueCreateInfos.emplace_back(queueCreateInfo);
  }

  VkPhysicalDeviceExtendedDynamicStateFeaturesEXT features4{
      .sType =
          VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT,
      .extendedDynamicState = true,
  };
  VkPhysicalDeviceVulkan13Features features3{
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
      .pNext = &features4,
      .synchronization2 = true,
      .dynamicRendering = true,
  };
  VkPhysicalDeviceVulkan11Features features2{
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
      .pNext = &features3,
      .shaderDrawParameters = true,
  };
  VkPhysicalDeviceFeatures2 features1{
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
      .pNext = &features2,
  };

  VkDeviceCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .pNext = &features1,
      .queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size()),
      .pQueueCreateInfos = queueCreateInfos.data(),
      .enabledLayerCount = static_cast<uint32_t>(context.layers.size()),
      .ppEnabledLayerNames = context.layers.data(),
      .enabledExtensionCount =
          static_cast<uint32_t>(context.deviceExtensions.size()),
      .ppEnabledExtensionNames = context.deviceExtensions.data(),
  };

  VkResult result = vkCreateDevice(context.physicalDevice, &createInfo, nullptr,
                                   &context.device);
  assertOrThrow(result == VK_SUCCESS, "Failed to create logical device");
  vkGetDeviceQueue(context.device, context.indices.graphicsQueueIndex.value(),
                   0, &context.graphicsQueue);
  vkGetDeviceQueue(context.device, context.indices.presentQueueIndex.value(), 0,
                   &context.presentQueue);
}

void findPhysicalDevice(VkContext &context) {
  uint32_t deviceCount = 0;
  vkEnumeratePhysicalDevices(context.instance, &deviceCount, nullptr);
  std::vector<VkPhysicalDevice> devices(deviceCount);
  vkEnumeratePhysicalDevices(context.instance, &deviceCount, devices.data());

  for (VkPhysicalDevice device : devices) {
    if (isDeviceSuitable(context, device)) {
      context.physicalDevice = device;
      break;
    }
  }
  assertOrThrow(context.physicalDevice != VK_NULL_HANDLE,
                "Failed to load physical device");
}

bool isDeviceSuitable(VkContext &context, VkPhysicalDevice device) {
  VkPhysicalDeviceProperties properties;
  vkGetPhysicalDeviceProperties(device, &properties);
  bool supportsVulkan1_3 = properties.apiVersion >= VK_API_VERSION_1_3;
  if (!supportsVulkan1_3) {
    return false;
  }

  VkPhysicalDeviceExtendedDynamicStateFeaturesEXT features4{
      .sType =
          VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT,
  };
  VkPhysicalDeviceVulkan13Features features3{
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
      .pNext = &features4,
  };
  VkPhysicalDeviceVulkan11Features features2{
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
      .pNext = &features3,
  };
  VkPhysicalDeviceFeatures2 features1{
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
      .pNext = &features2,
  };
  vkGetPhysicalDeviceFeatures2(device, &features1);
  if (!features2.shaderDrawParameters || !features3.dynamicRendering ||
      !features4.extendedDynamicState) {
    return false;
  }

  QueueFamilyIndices indices = findQueueFamilies(context.surface, device);
  if (!indices.isValid()) {
    return false;
  }

  bool extensionsSupported =
      checkDeviceExtensionSupport(context.deviceExtensions, device);
  if (!extensionsSupported) {
    return false;
  }

  context.indices = std::move(indices);
  return true;
}

SwapchainDetails findSwapchainDetails(VkPhysicalDevice device,
                                      VkSurfaceKHR surface) {
  VkSurfaceCapabilitiesKHR capabilities;
  vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &capabilities);

  uint32_t formatCount;
  vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, nullptr);
  std::vector<VkSurfaceFormatKHR> formats(formatCount);
  vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount,
                                       formats.data());

  uint32_t presentModeCount;
  vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &presentModeCount,
                                            nullptr);
  std::vector<VkPresentModeKHR> presentModes(presentModeCount);
  vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &presentModeCount,
                                            presentModes.data());
  return {capabilities, formats, presentModes};
};

VkSurfaceFormatKHR chooseSwapSurfaceFormat(
    const std::vector<VkSurfaceFormatKHR> &availableFormats) {
  for (const VkSurfaceFormatKHR &availableFormat : availableFormats) {
    if (availableFormat.format == VK_FORMAT_B8G8R8A8_SRGB &&
        availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
      return availableFormat;
    }
  }
  return availableFormats[0];
}

VkPresentModeKHR chooseSwapPresentMode(
    const std::vector<VkPresentModeKHR> &availablePresentModes) {
  for (const VkPresentModeKHR &availablePresentMode : availablePresentModes) {
    if (availablePresentMode == VK_PRESENT_MODE_MAILBOX_KHR) {
      return availablePresentMode;
    }
  }
  return VK_PRESENT_MODE_FIFO_KHR;
}

VkExtent2D chooseSwapExtent(const VkContext &context,
                            const VkSurfaceCapabilitiesKHR &capabilities) {
  if (capabilities.currentExtent.width != UINT32_MAX) {
    return capabilities.currentExtent;
  } else {
    VkExtent2D actualExtent{
        static_cast<uint32_t>(context.width),
        static_cast<uint32_t>(context.height),
    };

    actualExtent.width =
        std::clamp(actualExtent.width, capabilities.minImageExtent.width,
                   capabilities.maxImageExtent.width);
    actualExtent.height =
        std::clamp(actualExtent.height, capabilities.minImageExtent.height,
                   capabilities.maxImageExtent.height);

    return actualExtent;
  }
}

QueueFamilyIndices findQueueFamilies(VkSurfaceKHR surface,
                                     VkPhysicalDevice device) {
  QueueFamilyIndices indices;
  uint32_t queueFamilyCount = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);
  std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
  vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount,
                                           queueFamilies.data());

  int i = 0;
  for (const VkQueueFamilyProperties &queueFamily : queueFamilies) {
    if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
      indices.graphicsQueueIndex = i;
    }
    VkBool32 presentSupport = false;
    vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &presentSupport);
    if (presentSupport) {
      indices.presentQueueIndex = i;
    }
    if (indices.isValid()) {
      break;
    }
    i++;
  }
  return indices;
}

bool checkDeviceExtensionSupport(
    const std::vector<const char *> deviceExtensions, VkPhysicalDevice device) {
  uint32_t extensionCount;
  vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount,
                                       nullptr);
  std::vector<VkExtensionProperties> availableExtensions(extensionCount);
  vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount,
                                       availableExtensions.data());

  std::set<std::string> requiredExtensions(deviceExtensions.begin(),
                                           deviceExtensions.end());
  for (const VkExtensionProperties &extension : availableExtensions) {
    requiredExtensions.erase(extension.extensionName);
  }
  return requiredExtensions.empty();
}

void checkLayers(const VkContext &context) {
  if (context.layers.empty()) {
    return;
  }
  uint32_t layerCount = 0;
  vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
  assertOrThrow(layerCount > 0, "Failed to find Vulkan layers");
  std::vector<VkLayerProperties> availableLayers(layerCount);
  vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());

  std::set<const char *, CStrCompare> remainingLayers(context.layers.cbegin(),
                                                      context.layers.cend());
  for (int i = 0; i < layerCount && !remainingLayers.empty(); ++i) {
    remainingLayers.erase(availableLayers[i].layerName);
  }
  assertOrThrow(remainingLayers.empty(), "Failed to find all required layers");
}

void checkExtensions(const VkContext &context) {
  if (context.extensions.empty()) {
    return;
  }
  uint32_t extensionCount = 0;
  vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);
  assertOrThrow(extensionCount > 0, "Failed to find Vulkan extensions");
  std::vector<VkExtensionProperties> availableExtensions(extensionCount);
  vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount,
                                         availableExtensions.data());

  std::set<const char *, CStrCompare> remainingExtensions(
      context.extensions.cbegin(), context.extensions.cend());
  for (int i = 0; i < extensionCount && !remainingExtensions.empty(); ++i) {
    remainingExtensions.erase(availableExtensions[i].extensionName);
  }
  assertOrThrow(remainingExtensions.empty(),
                "Failed to find all required extensions");
}

VkDebugUtilsMessengerCreateInfoEXT
createDebugCallbackInfo(PFN_vkDebugUtilsMessengerCallbackEXT callback) {
  if (!enableValidationLayers) {
    return {};
  }
  return {
      .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
      .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
      .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                     VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                     VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
      .pfnUserCallback = callback,
  };
}

void createInstance(
    VkContext &context,
    const VkDebugUtilsMessengerCreateInfoEXT &callbackCreateInfo) {
  VkApplicationInfo applicationInfo{
      .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
      .pApplicationName = "Escher",
      .engineVersion = 1,
      .apiVersion = VK_API_VERSION_1_3,
  };

  VkInstanceCreateInfo instanceInfo{
      .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pNext = [&callbackCreateInfo] -> const void * {
        if (enableValidationLayers) {
          return &callbackCreateInfo;
        }
        return nullptr;
      }(),
      .pApplicationInfo = &applicationInfo,
      .enabledLayerCount = static_cast<uint32_t>(context.layers.size()),
      .ppEnabledLayerNames = context.layers.data(),
      .enabledExtensionCount = static_cast<uint32_t>(context.extensions.size()),
      .ppEnabledExtensionNames = context.extensions.data(),
  };

  VkResult result = vkCreateInstance(&instanceInfo, nullptr, &context.instance);
  assertOrThrow(result == VK_SUCCESS, "Failed to create Vulkan instance");
}

void createSurface(VkContext &context) {
  VkWin32SurfaceCreateInfoKHR surfaceCreateInfo{
      .sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR,
      .hinstance = context.hInstance,
      .hwnd = context.hwnd,
  };
  VkResult result = CreateWin32SurfaceKHR(context.instance, &surfaceCreateInfo,
                                          nullptr, &context.surface);
  assertOrThrow(result == VK_SUCCESS, "Failed to create surface.");
}

void createSwapchain(VkContext &context, VkSwapchainKHR oldSwapchain) {
  context.swapchainDetails =
      findSwapchainDetails(context.physicalDevice, context.surface);
  VkSurfaceFormatKHR surfaceFormat =
      chooseSwapSurfaceFormat(context.swapchainDetails.formats);
  VkPresentModeKHR presentMode =
      chooseSwapPresentMode(context.swapchainDetails.presentModes);
  VkExtent2D extent =
      chooseSwapExtent(context, context.swapchainDetails.capabilities);

  uint32_t imageCount = context.swapchainDetails.capabilities.minImageCount + 1;
  if (context.swapchainDetails.capabilities.maxImageCount > 0 &&
      imageCount > context.swapchainDetails.capabilities.maxImageCount) {
    imageCount = context.swapchainDetails.capabilities.maxImageCount;
  }

  VkSwapchainCreateInfoKHR createInfo{
      .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
      .surface = context.surface,
      .minImageCount = imageCount,
      .imageFormat = surfaceFormat.format,
      .imageColorSpace = surfaceFormat.colorSpace,
      .imageExtent = extent,
      .imageArrayLayers = 1,
      .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
      .preTransform = context.swapchainDetails.capabilities.currentTransform,
      .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
      .presentMode = presentMode,
      .clipped = VK_TRUE,
      .oldSwapchain = oldSwapchain,
  };

  if (context.indices.graphicsQueueIndex != context.indices.presentQueueIndex) {
    uint32_t queueFamilyIndices[]{context.indices.graphicsQueueIndex.value(),
                                  context.indices.presentQueueIndex.value()};
    createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
    createInfo.queueFamilyIndexCount = 2;
    createInfo.pQueueFamilyIndices = queueFamilyIndices;
  } else {
    createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    createInfo.queueFamilyIndexCount = 0;
    createInfo.pQueueFamilyIndices = nullptr;
  }

  VkResult result = vkCreateSwapchainKHR(context.device, &createInfo, nullptr,
                                         &context.swapchain);
  assertOrThrow(result == VK_SUCCESS, "Failed to create swapchain");

  vkGetSwapchainImagesKHR(context.device, context.swapchain, &imageCount,
                          nullptr);
  context.swapchainImages.resize(imageCount);
  vkGetSwapchainImagesKHR(context.device, context.swapchain, &imageCount,
                          context.swapchainImages.data());
  context.surfaceFormat = surfaceFormat;
  context.swapchainExtent = extent;
}

void recreateSwapchain(VkContext &context) {
  if (context.width == 0 || context.height == 0) {
    return;
  }
  VkSwapchainKHR oldSwapchain = context.swapchain;
  vkDeviceWaitIdle(context.device);
  if (oldSwapchain) {
    for (VkImageView imageView : context.swapchainImageViews) {
      vkDestroyImageView(context.device, imageView, nullptr);
    }
  }
  createSwapchain(context, oldSwapchain);
  vkDestroySwapchainKHR(context.device, oldSwapchain, nullptr);
  createImageViews(context);
}

void createImageViews(VkContext &context) {
  context.swapchainImageViews.resize(context.swapchainImages.size());
  for (size_t i = 0; i < context.swapchainImageViews.size(); i++) {
    VkImageViewCreateInfo createInfo{
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = context.swapchainImages[i],
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = context.surfaceFormat.format,
        .components =
            {
                .r = VK_COMPONENT_SWIZZLE_IDENTITY,
                .g = VK_COMPONENT_SWIZZLE_IDENTITY,
                .b = VK_COMPONENT_SWIZZLE_IDENTITY,
                .a = VK_COMPONENT_SWIZZLE_IDENTITY,
            },
        .subresourceRange =
            {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1,
            },
    };

    VkResult result = vkCreateImageView(context.device, &createInfo, nullptr,
                                        &context.swapchainImageViews[i]);
    assertOrThrow(result == VK_SUCCESS, "Failed to create image view");
  }
}

void createDebugCallback(
    VkContext &context,
    const VkDebugUtilsMessengerCreateInfoEXT &callbackCreateInfo) {
  if (!enableValidationLayers) {
    return;
  }
  VkResult result = CreateDebugUtilsMessengerEXT(
      context.instance, &callbackCreateInfo, nullptr, &context.debugCallback);
  assertOrThrow(result == VK_SUCCESS, "Failed to create degub callback.");
}

size_t frame = 0;
void loop(VkContext &context) {
  MSG msg{};
  bool running = true;
  while (running) {
    while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) {
        running = false;
      }
      TranslateMessage(&msg);
      DispatchMessage(&msg);
    }
    if (context.width != 0 && context.height != 0) {
      drawFrame(context);
    }
  }
  vkDeviceWaitIdle(context.device);
}

void cleanup(const VkContext &context) {
  for (VkSemaphore semaphore : context.presentSemaphores) {
    vkDestroySemaphore(context.device, semaphore, nullptr);
  }
  for (VkSemaphore semaphore : context.renderSemaphores) {
    vkDestroySemaphore(context.device, semaphore, nullptr);
  }
  for (VkFence fence : context.drawFences) {
    vkDestroyFence(context.device, fence, nullptr);
  }
  vkDestroyCommandPool(context.device, context.commandPool, nullptr);
  vkDestroyPipeline(context.device, context.pipeline, nullptr);
  vkDestroyPipelineLayout(context.device, context.pipelineLayout, nullptr);
  for (VkImageView imageView : context.swapchainImageViews) {
    vkDestroyImageView(context.device, imageView, nullptr);
  }
  vkDestroySwapchainKHR(context.device, context.swapchain, nullptr);
  vkDestroySurfaceKHR(context.instance, context.surface, nullptr);
  vkDestroyDevice(context.device, nullptr);
  DestroyDebugUtilsMessengerEXT(context.instance, context.debugCallback,
                                nullptr);
  DestroyWindow(context.hwnd);
}

void loadExtensions(const VkContext &context) {
  CreateDebugUtilsMessengerEXT =
      (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
          context.instance, "vkCreateDebugUtilsMessengerEXT");
  DestroyDebugUtilsMessengerEXT =
      (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(
          context.instance, "vkDestroyDebugUtilsMessengerEXT");
  CreateWin32SurfaceKHR = (PFN_vkCreateWin32SurfaceKHR)vkGetInstanceProcAddr(
      context.instance, "vkCreateWin32SurfaceKHR");
  assertOrThrow(CreateDebugUtilsMessengerEXT && CreateWin32SurfaceKHR &&
                    CreateWin32SurfaceKHR,
                "Failed to load extensions");
};

VKAPI_ATTR VkBool32 VKAPI_CALL
debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
              VkDebugUtilsMessageTypeFlagsEXT messageType,
              const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData,
              void *pUserData) {
  std::println("(DEBUG) {0}", pCallbackData->pMessage);
  return VK_FALSE;
}

void framebufferResizeCallback(VkContext &context, int width, int height) {
  if (context.width == width && context.height == height) {
    std::println("Same size {0}:{1}", width, height);
    return;
  }
  context.framebufferResized = true;
  context.width = width;
  context.height = height;
}

PFN_vkCreateDebugUtilsMessengerEXT CreateDebugUtilsMessengerEXT = nullptr;
PFN_vkDestroyDebugUtilsMessengerEXT DestroyDebugUtilsMessengerEXT = nullptr;
PFN_vkCreateWin32SurfaceKHR CreateWin32SurfaceKHR = nullptr;