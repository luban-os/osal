# osal

The implementation of [opensal](https://github.com/openlifa/opensal): a program's windows, upon whatever displays
[openhal](https://github.com/openlifa/openhal) gives.

A part of [Luban OS](https://github.com/luban-os/luban), and of use without it. C++23 modules. Nothing in it is any system's: the
program `osal` is one ok image, and what differs lies beneath, in openkal and in [ohal](https://github.com/luban-os/ohal).

> **Status: in development.** Windows on Linux, macOS and Windows, a machine's monitor, windows in memory, and windows on another device.

```cpp
import osal.client;

auto to = osal::client::Surfaces::open();        // the provider OPENSAL names, or `osal`
osal::client::Window window{*to, {.title = "Hello", .name = "hello", .width = 640, .height = 480}};
```

| Path | What it holds |
|---|---|
| [`modules/server`](modules/server) | the rules: surfaces, a person's acts, what a confined program is given |
| [`modules/client`](modules/client), [`modules/vulkan`](modules/vulkan) | a program's side: windows and their pictures, or those Vulkan draws |
| [`modules/screen`](modules/screen), [`modules/letters`](modules/letters) | all surfaces upon one display, where no other system has windows |
| [`modules/far`](modules/far) | a program's windows on another device, over a stream of bytes |
| [`modules/record`](modules/record) | what happened to a program's windows, in a file, and said to it again |
| [`modules/headless`](modules/headless) | surfaces in memory, and the hands and eyes of who uses a program by them |
| [`apps/osal`](apps/osal) | the program |
| [`apps/session`](apps/session) | `osal-session`: records what happens to a program, and has it happen again |
| [`apps/letter`](apps/letter), [`apps/triangle`](apps/triangle) | small programs with windows, to try it with |

## What it is not

- Not a window system: on a desktop its windows are that system's, by ohal; alone it shows one program at a time.
- Not a toolkit: a program draws its pictures itself, or by a library of its own.

## Documents

[Architecture](docs/architecture.md) | [using it](docs/using.md)

## Build and test

```bash
xlings install                                    # mcpp, mtest and okrun, as xlings.toml pins them
mcpp build -p apps/osal --target x86_64-openkal   # the image
mtest run --set full
```

## License

Apache-2.0.
