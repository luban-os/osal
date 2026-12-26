# triangle

A window that Vulkan draws in: a triangle that turns, by [mvulkan](https://github.com/luban-os/mvulkan) and `osal.vulkan`. It is an ok image
as `letter` is. `triangle --check` draws for a moment, says how long a picture took and ends with 0 when all were seen; CI does so with a
card in software on Linux and Windows, and with the machine's own on macOS.

```bash
OPENSAL=osal.oke OPENHAL_GPU=openhal-gpu okrun triangle.oke
```

`src/shaders.cppm` is made from `shaders/` by `shaders/make.sh`.
