// osal.triangle: a triangle that turns, drawn by Vulkan into any of mvulkan's windows.
module;
#include <vulkan/vulkan_core.h>
export module osal.triangle;

import std;
import luban.mvulkan;

export namespace osal {

class Triangle {
public:
    // With the first card there is; or why there is none. The window stays the caller's, and there for longer than this.
    static std::expected<std::unique_ptr<Triangle>, std::string> in(luban::mvulkan::Window& window);
    ~Triangle();
    Triangle(const Triangle&) = delete;
    Triangle& operator=(const Triangle&) = delete;

    // One picture, turned so far, for the size the window has. Waits while the window has none to draw into. False when no more can be drawn.
    bool draw(float turned);
    // The card's name.
    std::string card() const;

private:
    struct Drawn;
    explicit Triangle(std::unique_ptr<Drawn> drawn);
    std::unique_ptr<Drawn> d_;
};

}  // namespace osal

module :private;

import osal.triangle.shaders;

namespace osal {

namespace {

constexpr VkFormat    kFormat = VK_FORMAT_B8G8R8A8_UNORM;
constexpr std::size_t kAtOnce = 2;    // pictures the card is given before the first of them is drawn

struct Failed { std::string what; };
void well(VkResult r, std::string_view what) {
    if (r != VK_SUCCESS) throw Failed{std::format("{}: {}", what, static_cast<int>(r))};
}

}  // namespace

struct Triangle::Drawn {
    struct Picture { VkImage image {}; VkImageView view {}; VkSemaphore drawn {}; };
    struct Turn { VkCommandBuffer commands {}; VkSemaphore there {}; VkFence done {}; };

    luban::mvulkan::Window&     window;
    VkInstance                  instance {};
    VkSurfaceKHR                surface {};
    VkPhysicalDevice            card {};
    VkPhysicalDeviceProperties  is {};
    std::uint32_t               family { 0 };
    VkDevice                    device {};
    VkQueue                     queue {};
    VkCommandPool               pool {};
    std::array<Turn, kAtOnce>   turns {};
    std::size_t                 turn { 0 };
    VkPipelineLayout            layout {};
    VkPipeline                  pipeline {};
    VkSwapchainKHR              swapchain {};
    VkExtent2D                  size {};
    std::vector<Picture>        pictures;

    explicit Drawn(luban::mvulkan::Window& w) : window{w} {}
    ~Drawn() {
        if (device) {
            of_device<PFN_vkDeviceWaitIdle>("vkDeviceWaitIdle")(device);
            lets_pictures_go();
            for (const auto& t : turns) destroys<PFN_vkDestroySemaphore>("vkDestroySemaphore", t.there), destroys<PFN_vkDestroyFence>("vkDestroyFence", t.done);
            destroys<PFN_vkDestroySwapchainKHR>("vkDestroySwapchainKHR", swapchain);
            destroys<PFN_vkDestroyPipeline>("vkDestroyPipeline", pipeline);
            destroys<PFN_vkDestroyPipelineLayout>("vkDestroyPipelineLayout", layout);
            destroys<PFN_vkDestroyCommandPool>("vkDestroyCommandPool", pool);
            of_device<PFN_vkDestroyDevice>("vkDestroyDevice")(device, nullptr);
        }
        if (surface) of_instance<PFN_vkDestroySurfaceKHR>("vkDestroySurfaceKHR")(instance, surface, nullptr);
        if (instance) of_instance<PFN_vkDestroyInstance>("vkDestroyInstance")(instance, nullptr);
    }

    // Vulkan's functions, by their names.
    template <class F> F of_instance(const char* name) const { return reinterpret_cast<F>(luban::mvulkan::get_instance_proc_addr(instance, name)); }
    template <class F> F of_device(const char* name) const { return reinterpret_cast<F>(luban::mvulkan::get_device_proc_addr(device, name)); }
    template <class F, class H> void destroys(const char* name, H what) const { if (what) of_device<F>(name)(device, what, nullptr); }

    void begin() {
        const char*                extensions[]{VK_KHR_SURFACE_EXTENSION_NAME};
        const VkApplicationInfo    app{.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "triangle", .apiVersion = VK_API_VERSION_1_3};
        const VkInstanceCreateInfo made{.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app, .enabledExtensionCount = 1, .ppEnabledExtensionNames = extensions};
        if (of_instance<PFN_vkCreateInstance>("vkCreateInstance")(&made, nullptr, &instance) != VK_SUCCESS) throw Failed{luban::mvulkan::trouble()};
        surface = luban::mvulkan::surface_of(instance, window);

        std::uint32_t one = 1;
        if (of_instance<PFN_vkEnumeratePhysicalDevices>("vkEnumeratePhysicalDevices")(instance, &one, &card) < 0 || one == 0) throw Failed{"there is no graphics card"};
        of_instance<PFN_vkGetPhysicalDeviceProperties>("vkGetPhysicalDeviceProperties")(card, &is);
        const auto    families = of_instance<PFN_vkGetPhysicalDeviceQueueFamilyProperties>("vkGetPhysicalDeviceQueueFamilyProperties");
        std::uint32_t many = 0;
        families(card, &many, nullptr);
        std::vector<VkQueueFamilyProperties> all(many);
        families(card, &many, all.data());
        const auto draws = std::ranges::find_if(all, [](const auto& f) { return (f.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0; });
        if (draws == all.end()) throw Failed{"the graphics card draws nothing"};
        family = static_cast<std::uint32_t>(draws - all.begin());

        const float                              first = 1;
        const VkDeviceQueueCreateInfo            queues{.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &first};
        const char*                              swapchains[]{VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkPhysicalDeviceVulkan13Features         newer{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, .dynamicRendering = VK_TRUE};
        const VkDeviceCreateInfo                 with{.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &newer, .queueCreateInfoCount = 1, .pQueueCreateInfos = &queues,
                                                      .enabledExtensionCount = 1, .ppEnabledExtensionNames = swapchains};
        well(of_instance<PFN_vkCreateDevice>("vkCreateDevice")(card, &with, nullptr, &device), "vkCreateDevice");
        of_device<PFN_vkGetDeviceQueue>("vkGetDeviceQueue")(device, family, 0, &queue);

        const VkCommandPoolCreateInfo pools{.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = family};
        well(of_device<PFN_vkCreateCommandPool>("vkCreateCommandPool")(device, &pools, nullptr, &pool), "vkCreateCommandPool");
        for (auto& t : turns) {
            const VkCommandBufferAllocateInfo commands{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool, .commandBufferCount = 1};
            const VkFenceCreateInfo           fence{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
            well(of_device<PFN_vkAllocateCommandBuffers>("vkAllocateCommandBuffers")(device, &commands, &t.commands), "vkAllocateCommandBuffers");
            well(of_device<PFN_vkCreateFence>("vkCreateFence")(device, &fence, nullptr, &t.done), "vkCreateFence");
            t.there = semaphore();
        }
        makes_the_pipeline();
    }
    VkSemaphore semaphore() const {
        const VkSemaphoreCreateInfo info{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkSemaphore                 made{};
        well(of_device<PFN_vkCreateSemaphore>("vkCreateSemaphore")(device, &info, nullptr, &made), "vkCreateSemaphore");
        return made;
    }
    VkShaderModule shader(std::span<const std::uint32_t> words) const {
        const VkShaderModuleCreateInfo info{.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = words.size_bytes(), .pCode = words.data()};
        VkShaderModule                 made{};
        well(of_device<PFN_vkCreateShaderModule>("vkCreateShaderModule")(device, &info, nullptr, &made), "vkCreateShaderModule");
        return made;
    }
    void makes_the_pipeline() {
        const VkPushConstantRange        place{VK_SHADER_STAGE_VERTEX_BIT, 0, 16};
        const VkPipelineLayoutCreateInfo layouts{.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .pushConstantRangeCount = 1, .pPushConstantRanges = &place};
        well(of_device<PFN_vkCreatePipelineLayout>("vkCreatePipelineLayout")(device, &layouts, nullptr, &layout), "vkCreatePipelineLayout");
        const auto vertex = shader(shaders::triangle_vert), fragment = shader(shaders::triangle_frag);
        const std::array stages{VkPipelineShaderStageCreateInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vertex, .pName = "main"},
                                VkPipelineShaderStageCreateInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fragment, .pName = "main"}};
        const VkPipelineVertexInputStateCreateInfo   nothing{.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        const VkPipelineInputAssemblyStateCreateInfo triangles{.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
        const VkPipelineViewportStateCreateInfo      viewport{.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
        const VkPipelineRasterizationStateCreateInfo filled{.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
        const VkPipelineMultisampleStateCreateInfo   once{.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
        const VkPipelineColorBlendAttachmentState    over{.colorWriteMask = 0xf};
        const VkPipelineColorBlendStateCreateInfo    colours{.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &over};
        constexpr VkDynamicState                     later[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        const VkPipelineDynamicStateCreateInfo       dynamic{.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = later};
        const VkPipelineRenderingCreateInfo          into{.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, .colorAttachmentCount = 1, .pColorAttachmentFormats = &kFormat};
        const VkGraphicsPipelineCreateInfo           info{.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .pNext = &into, .stageCount = 2, .pStages = stages.data(), .pVertexInputState = &nothing,
                                                          .pInputAssemblyState = &triangles, .pViewportState = &viewport, .pRasterizationState = &filled, .pMultisampleState = &once,
                                                          .pColorBlendState = &colours, .pDynamicState = &dynamic, .layout = layout};
        const auto made = of_device<PFN_vkCreateGraphicsPipelines>("vkCreateGraphicsPipelines")(device, {}, 1, &info, nullptr, &pipeline);
        destroys<PFN_vkDestroyShaderModule>("vkDestroyShaderModule", vertex), destroys<PFN_vkDestroyShaderModule>("vkDestroyShaderModule", fragment);
        well(made, "vkCreateGraphicsPipelines");
    }

    void lets_pictures_go() {
        for (const auto& p : pictures) destroys<PFN_vkDestroyImageView>("vkDestroyImageView", p.view), destroys<PFN_vkDestroySemaphore>("vkDestroySemaphore", p.drawn);
        pictures.clear();
    }
    // The pictures of the size the window has now.
    void resizes() {
        well(of_device<PFN_vkDeviceWaitIdle>("vkDeviceWaitIdle")(device), "vkDeviceWaitIdle");
        lets_pictures_go();
        VkSurfaceCapabilitiesKHR can{};
        well(of_instance<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>("vkGetPhysicalDeviceSurfaceCapabilitiesKHR")(card, surface, &can), "the window's capabilities");
        size = can.currentExtent;
        if (size.width == 0 || size.height == 0) throw Failed{"the window has no size"};
        const auto                     before = swapchain;
        const VkSwapchainCreateInfoKHR info{.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = surface, .minImageCount = can.minImageCount + 1, .imageFormat = kFormat,
                                            .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, .imageExtent = size, .imageArrayLayers = 1, .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                                            .preTransform = can.currentTransform, .compositeAlpha = static_cast<VkCompositeAlphaFlagBitsKHR>(can.supportedCompositeAlpha),
                                            .presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = VK_TRUE, .oldSwapchain = before};
        well(of_device<PFN_vkCreateSwapchainKHR>("vkCreateSwapchainKHR")(device, &info, nullptr, &swapchain), "vkCreateSwapchainKHR");
        destroys<PFN_vkDestroySwapchainKHR>("vkDestroySwapchainKHR", before);
        const auto    images = of_device<PFN_vkGetSwapchainImagesKHR>("vkGetSwapchainImagesKHR");
        std::uint32_t many = 0;
        images(device, swapchain, &many, nullptr);
        std::vector<VkImage> all(many);
        well(images(device, swapchain, &many, all.data()), "vkGetSwapchainImagesKHR");
        for (const auto image : all) {
            const VkImageViewCreateInfo view{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = kFormat,
                                             .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            auto& p = pictures.emplace_back(image);
            well(of_device<PFN_vkCreateImageView>("vkCreateImageView")(device, &view, nullptr, &p.view), "vkCreateImageView");
            p.drawn = semaphore();
        }
    }

    void draw(float turned) {
        if (pictures.empty() || window.size().width != size.width || window.size().height != size.height) resizes();
        auto& t = turns[turn];
        well(of_device<PFN_vkWaitForFences>("vkWaitForFences")(device, 1, &t.done, VK_TRUE, UINT64_MAX), "vkWaitForFences");
        std::uint32_t index = 0;
        const auto    got = of_device<PFN_vkAcquireNextImageKHR>("vkAcquireNextImageKHR")(device, swapchain, UINT64_MAX, t.there, {}, &index);
        if (got == VK_ERROR_OUT_OF_DATE_KHR) return void(size = {});    // the next is of the size it has by then
        well(got, "vkAcquireNextImageKHR");
        well(of_device<PFN_vkResetFences>("vkResetFences")(device, 1, &t.done), "vkResetFences");
        records(t.commands, pictures[index], turned);
        constexpr VkPipelineStageFlags at = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        const VkSubmitInfo submit{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = 1, .pWaitSemaphores = &t.there, .pWaitDstStageMask = &at, .commandBufferCount = 1,
                                  .pCommandBuffers = &t.commands, .signalSemaphoreCount = 1, .pSignalSemaphores = &pictures[index].drawn};
        well(of_device<PFN_vkQueueSubmit>("vkQueueSubmit")(queue, 1, &submit, t.done), "vkQueueSubmit");
        const VkPresentInfoKHR present{.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = 1, .pWaitSemaphores = &pictures[index].drawn, .swapchainCount = 1, .pSwapchains = &swapchain, .pImageIndices = &index};
        const auto shown = of_device<PFN_vkQueuePresentKHR>("vkQueuePresentKHR")(queue, &present);
        if (shown != VK_ERROR_OUT_OF_DATE_KHR) well(shown, "vkQueuePresentKHR");
        turn = (turn + 1) % kAtOnce;
    }
    void records(VkCommandBuffer to, const Picture& picture, float turned) const {
        const VkCommandBufferBeginInfo once{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        well(of_device<PFN_vkBeginCommandBuffer>("vkBeginCommandBuffer")(to, &once), "vkBeginCommandBuffer");
        const auto becomes = [&](VkImageLayout from, VkImageLayout layout_after, VkAccessFlags before, VkAccessFlags after) {
            const VkImageMemoryBarrier barrier{.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = before, .dstAccessMask = after, .oldLayout = from, .newLayout = layout_after,
                                               .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = picture.image, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            of_device<PFN_vkCmdPipelineBarrier>("vkCmdPipelineBarrier")(to, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        };
        becomes(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        const VkRenderingAttachmentInfo into{.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, .imageView = picture.view, .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                             .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .clearValue = {.color = {.float32 = {0.1f, 0.12f, 0.16f, 1}}}};
        const VkRenderingInfo           all{.sType = VK_STRUCTURE_TYPE_RENDERING_INFO, .renderArea = {{0, 0}, size}, .layerCount = 1, .colorAttachmentCount = 1, .pColorAttachments = &into};
        of_device<PFN_vkCmdBeginRendering>("vkCmdBeginRendering")(to, &all);
        of_device<PFN_vkCmdBindPipeline>("vkCmdBindPipeline")(to, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        const VkViewport whole{0, 0, static_cast<float>(size.width), static_cast<float>(size.height), 0, 1};
        const VkRect2D   scissor{{0, 0}, size};
        of_device<PFN_vkCmdSetViewport>("vkCmdSetViewport")(to, 0, 1, &whole);
        of_device<PFN_vkCmdSetScissor>("vkCmdSetScissor")(to, 0, 1, &scissor);
        // About the line from its top to its foot.
        const std::array<float, 4> place{0, 0, 1.4f * std::cos(turned), 1.4f};
        of_device<PFN_vkCmdPushConstants>("vkCmdPushConstants")(to, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof place, place.data());
        of_device<PFN_vkCmdDraw>("vkCmdDraw")(to, 3, 1, 0, 0);
        of_device<PFN_vkCmdEndRendering>("vkCmdEndRendering")(to);
        becomes(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0);
        well(of_device<PFN_vkEndCommandBuffer>("vkEndCommandBuffer")(to), "vkEndCommandBuffer");
    }
};

Triangle::Triangle(std::unique_ptr<Drawn> drawn) : d_{std::move(drawn)} {}
Triangle::~Triangle() = default;

std::expected<std::unique_ptr<Triangle>, std::string> Triangle::in(luban::mvulkan::Window& window) {
    auto drawn = std::make_unique<Drawn>(window);
    try {
        drawn->begin();
    } catch (const Failed& f) { return std::unexpected(f.what); }
    return std::unique_ptr<Triangle>(new Triangle(std::move(drawn)));
}
bool Triangle::draw(float turned) {
    try {
        d_->draw(turned);
        return true;
    } catch (const Failed&) { return false; }
}
std::string Triangle::card() const { return d_->is.deviceName; }

}  // namespace osal
