# osal

The implementation of [opensal](https://github.com/openlifa/opensal): a program's windows, upon whatever displays
[openhal](https://github.com/openlifa/openhal) gives.

A part of [Luban OS](https://github.com/luban-os/luban). **Nothing in it is any system's**: the program `osal` is one ok image, the
same file on Linux, macOS and Windows, and what differs lies beneath, in openkal and in [ohal](https://github.com/luban-os/ohal).

```
a program ── opensal ──> osal ── openhal ──> openhal-display ──> windows of the system, or a machine's monitor
```

```cpp
import osal.client;

auto to = osal::client::Surfaces::open();        // the provider OPENSAL names, or `osal`
osal::client::Window window{*to, {.title = "Hello", .name = "hello", .width = 640, .height = 480}};
```

| Path | What it holds |
|---|---|
| [`modules/server`](modules/server) | the rules: surfaces, a person's acts, what a confined program is given |
| [`modules/client`](modules/client) | a program's side: windows and their pictures |
| [`modules/screen`](modules/screen) | all surfaces upon one display, where no other system has windows |
| [`modules/headless`](modules/headless) | surfaces in memory, and the hands and eyes of who uses a program by them |
| [`modules/vulkan`](modules/vulkan) | a window that Vulkan draws in, by [mvulkan](https://github.com/luban-os/mvulkan) |
| [`modules/letters`](modules/letters) | a few letters, for what is drawn without a system's |
| [`apps/osal`](apps/osal) | the program |
| [`apps/letter`](apps/letter), [`apps/triangle`](apps/triangle) | small programs with windows, to try it with |

[Architecture](docs/architecture.md) | [using it](docs/using.md)

## Build and test

```bash
xlings install                                    # mcpp, mtest and okrun, as .xlings.json pins them
mcpp build --workspace                            # for this system
mcpp build -p apps/osal --target x86_64-openkal   # the image
mtest run --set full
```

Apache-2.0.
