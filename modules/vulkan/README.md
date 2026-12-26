# vulkan

`osal.vulkan`: a surface that Vulkan draws in, by [mvulkan](https://github.com/luban-os/mvulkan), which is a driver that belongs to no
platform. The card writes a picture into memory that the provider of the surfaces has as well, and nothing copies it on the way.

```cpp
import osal.vulkan;

auto to = osal::client::Surfaces::open();
osal::vulkan::Window window{*to, {.title = "Hello", .name = "hello", .width = 640, .height = 480}};
window.comes(std::chrono::seconds{10});
VkSurfaceKHR surface = luban::mvulkan::surface_of(instance, window);      // and from here on it is Vulkan
```

- A swapchain has the size the window has. When a person makes it larger, acquiring says `VK_ERROR_OUT_OF_DATE_KHR`.
- A picture is shown when the one before was: a program draws as often as its screen shows, and once a second while nobody sees it.
- Within the provider's border a picture is opaque; without it, its fourth byte is the opacity
  (`VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR`).

[`apps/triangle`](../../apps/triangle) is a whole program.
