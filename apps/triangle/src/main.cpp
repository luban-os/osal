// triangle: a window that Vulkan draws in, for a person who tries it and for the checks. The card is had through mvulkan's provider
// (OPENHAL_GPU, or `openhal-gpu`), and the window through osal; no picture is copied by a processor until the screen has it.
//
//   triangle            until its window is closed
//   triangle --check    draws for a moment, says how long a picture took, and ends: 0 when all of them were seen
import std;
import osal.triangle;
import osal.vulkan;

using namespace std::chrono;
namespace surface = opensal::surface;

int main(int argc, char** argv) {
    const bool check = argc > 1 && std::string_view(argv[1]) == "--check";
    const auto wrong = [](std::string_view why) { return std::println(std::cerr, "triangle: {}", why), 1; };
    auto to = osal::client::Surfaces::open();
    if (!to) return wrong(to.error());
    osal::vulkan::Window window{*to, surface::Open{.title = "A triangle", .name = "osal-triangle", .width = 640, .height = 480}};
    if (!window.comes(seconds{20})) return wrong(window.gone().value_or("no window comes"));
    auto triangle = osal::Triangle::in(window);
    if (!triangle) return wrong(triangle.error());
    std::println("drawn by {}", (*triangle)->card());

    constexpr std::uint64_t kChecked = 90;
    const auto began = steady_clock::now();
    for (std::uint64_t drawn = 0; !window.gone() && !(*to)->over(); ++drawn) {
        while (const auto message = (*to)->next())
            if (std::holds_alternative<surface::Asked>(*message)) return 0;
        if (!(*triangle)->draw(duration<float>(steady_clock::now() - began).count())) return wrong(luban::mvulkan::trouble().empty() ? "no more can be drawn" : luban::mvulkan::trouble());
        if (!check || drawn + 1 < kChecked) continue;
        // The last are shown by the driver's thread.
        for (const auto end = steady_clock::now() + seconds{20}; window.shown() < kChecked && steady_clock::now() < end;) std::this_thread::sleep_for(milliseconds{5});
        const auto each = duration<double, std::milli>(steady_clock::now() - began).count() / static_cast<double>(kChecked);
        std::println("{} of {} pictures were seen, one in {:.2f} ms", window.shown(), kChecked, each);
        return window.shown() == kChecked ? 0 : 1;
    }
    return 0;
}
