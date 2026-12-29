# Using osal

## The program

```
osal [--monitors] [--confined=<name>] [--parts=<name>,<name>...]
```

It is started by a program that has windows, with a connection as its input: the variable `OPENSAL` names it, or it lies beside that
program, beside the loader that runs it, or on `PATH`. It starts `openhal-display` for its displays, or uses what `OPENHAL_DISPLAY` names.

| Word | Meaning |
|---|---|
| `--monitors` | the screen may be taken whole: in a machine, where no other system has windows. Never before a person's own desktop |
| `--confined=<name>` | the program runs in the environment of this name, and is held to opensal §5.3 |
| `--parts=` | what is given, by opensal's names; without it, all there is |

It ends with 0 when the program does, with 3 where a person ended a program that did not answer.

## A program with windows

```cpp
import osal.client;

using namespace opensal::surface;

auto to = osal::client::Surfaces::open();
osal::client::Window window{*to, Open{.title = "Hello", .name = "hello", .width = 640, .height = 480}};
while (auto message = (*to)->wait(std::chrono::seconds{1})) {
    window.hear(*message);
    if (std::holds_alternative<Asked>(*message)) break;            // a person closes it
    if (auto canvas = window.next()) {                              // the last picture was seen: draw the next
        for (std::uint32_t y = 0; y < canvas->height; ++y) std::fill_n(canvas->row(y), canvas->width, 0xff204060u);
        window.show();
    }
}
```

`apps/letter` is a whole one: text, the clipboard, a menu, files that are dropped.

## A program that a card draws

`osal.vulkan` gives a window to Vulkan ([mvulkan](https://github.com/luban-os/mvulkan)); from there on it is Vulkan. The card writes a picture into
memory the provider of the surfaces has as well, so no processor copies it before the screen has it.

```cpp
import osal.vulkan;

osal::vulkan::Window window{*to, Open{.title = "Hello", .name = "hello", .width = 640, .height = 480}};
window.comes(std::chrono::seconds{10});                             // it has a size, which a swapchain asks for
VkSurfaceKHR surface = luban::mvulkan::surface_of(instance, window);
```

`apps/triangle` is a whole one. `OPENHAL_GPU` names the provider of cards, or `openhal-gpu` lies beside the program.

## A program without a screen

`osal::Headless` shows a program's windows in memory. What is there is asked for (`windows`, `sees`, and `png` for a file), and what a
person would do is done (`clicks`, `writes`, `strikes("Ctrl+S")`, `drops`). The person's own screen, keyboard and clipboard are not touched.

```cpp
osal::Headless person;
osal::serve(program, person.stage());                               // on a thread of its own
person.clicks(1, 40, 20);
const auto file = osal::png(*person.sees(1));
```

## A program that is shown elsewhere

A program may go to other displays while it runs, or to none, and goes on (opensal 3.9). It draws nothing anew where the size and the density
are the same. Whoever serves it holds an `osal::Showing`, and asks from any thread:

```cpp
const auto showing = std::make_shared<osal::Showing>([](std::string_view why) { /* the displays are gone; the program is not */ });
osal::serve(program, here, {.showing = showing});                   // on a thread of its own; `here` may be none
if (const auto went = showing->upon(there); !went) std::println("it stays: {}", went.error());
showing->upon_none();
```

Without a `Showing` a program ends with the displays it began upon.

## What cannot be yet

| | Why |
|---|---|
| dragging out of a window | no provider of displays can: openhal has no message for it |
| a window upon another device | the `Stage` for it is not made: `Showing` is its beginning |
