// What a card draws comes to a person's window: from the memory it wrote, of the size the window has, and no more often than it is seen.
import std;
import mcpplibs.mtest;
import openhal.link;
import osal.headless;
import osal.server;
import osal.triangle;
import osal.vulkan;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;

namespace {

// A program and a person at its windows, in memory.
struct Desk {
    osal::Headless                            person;
    std::jthread                              serves;
    std::shared_ptr<osal::client::Surfaces>   to;

    Desk() {
        auto ends = openhal::link::End::pair();
        expect(fatal(ends.has_value()));
        serves = std::jthread{[this, end = ends->second] { osal::serve(end, person.stage()); }};
        ends->second.reset();
        auto met = osal::client::Surfaces::at({std::move(ends->first), nullptr});
        expect(fatal(met.has_value()));
        to = *std::move(met);
    }
};

std::unique_ptr<osal::Triangle> drawn_in(osal::vulkan::Window& window) {
    auto made = osal::Triangle::in(window);
    if (!made && !std::getenv("OPENHAL_GPU")) skip("OPENHAL_GPU names no provider: " + made.error());
    expect(fatal(made.has_value())) << made.error();
    return *std::move(made);
}

bool sooner(auto is) {
    for (int i = 0; i < 1000; ++i) {
        if (is()) return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

constexpr auto kColours = 0xffffffu;

}  // namespace

UTest Vulkan__WhatACardDrawsIsSeen{"Vulkan.WhatACardDrawsIsSeen", tag{"vulkan"}, clause{"SAL-VULKAN"}, [] {
    Desk desk;
    osal::vulkan::Window window{desk.to, {.title = "a", .name = "a", .width = 200, .height = 100}};
    expect(fatal(window.comes(10s)));
    const auto triangle = drawn_in(window);
    for (int i = 0; i < 40; ++i) expect(fatal(triangle->draw(0)));
    expect(sooner([&] { return window.shown() == 40; })) << window.shown();
    const auto seen = desk.person.sees(window.number());
    expect(fatal(seen && seen->width == 200 && seen->height == 100));
    const auto at = [&](std::uint32_t x, std::uint32_t y) { return seen->pixels[std::size_t{y} * seen->width + x] & kColours; };
    expect(at(2, 2) == at(197, 97) && at(2, 2) != at(100, 50)) << "the corners are the ground, and the middle is not";
    // Its three corners are of three colours: above red, at the right green, at the left blue.
    const auto most = [&](std::uint32_t x, std::uint32_t y) { const auto p = at(x, y); return std::array{p >> 16 & 255, p >> 8 & 255, p & 255}; };
    const auto top = most(100, 20), right = most(160, 82), left = most(40, 82);
    expect(top[0] > top[1] && top[0] > top[2] && right[1] > right[0] && right[1] > right[2] && left[2] > left[0] && left[2] > left[1]);
}};

UTest Vulkan__APersonMakesTheWindowLarger{"Vulkan.APersonMakesTheWindowLarger", tag{"vulkan"}, clause{"SAL-VULKAN"}, [] {
    Desk desk;
    osal::vulkan::Window window{desk.to, {.title = "a", .name = "a", .width = 200, .height = 100}};
    expect(fatal(window.comes(10s)));
    const auto triangle = drawn_in(window);
    for (std::uint32_t i = 0; i < 12; ++i) {
        desk.person.resizes(window.number(), 200 + 20 * i, 100 + 10 * i);
        for (int n = 0; n < 4; ++n) expect(fatal(triangle->draw(0)));
    }
    expect(sooner([&] { return window.state().wide == 420; }));
    const auto shown = window.shown();
    for (int n = 0; n < 4; ++n) expect(fatal(triangle->draw(0)));
    expect(sooner([&] { return window.shown() >= shown + 4; }));
    const auto seen = desk.person.sees(window.number());
    expect((seen && seen->width == 420 && seen->height == 210 && (seen->pixels[std::size_t{105} * 420 + 210] & kColours) != (seen->pixels[0] & kColours)));
}};

UTest Vulkan__AWindowThatIsThereGoesOnWithTheCards{"Vulkan.AWindowThatIsThereGoesOnWithTheCards", tag{"vulkan"}, clause{"SAL-VULKAN"}, [] {
    Desk desk;
    osal::client::Window       window{desk.to, opensal::surface::Open{.title = "a", .name = "a", .width = 200, .height = 100}};
    const auto hears = [&] {
        while (const auto message = desk.to->next()) window.hear(*message);
        return std::cref(window);
    };
    expect(fatal(sooner([&] { return hears().get().ready(); })));
    // A picture of the processor's first; the card's while nobody has said yet that it was seen.
    const auto canvas = window.next();
    expect(fatal(canvas.has_value()));
    std::ranges::fill(canvas->bytes, std::byte{0x80});
    window.show();
    {
        osal::vulkan::Window same{desk.to, window.number(), [&]() -> const osal::client::Window& { return hears().get(); }};
        const auto triangle = drawn_in(same);
        for (int i = 0; i < 6; ++i) expect(fatal(triangle->draw(0)));
        expect(sooner([&] { return same.shown() >= 6; })) << same.shown();
        const auto seen = desk.person.sees(window.number());
        expect((seen && (seen->pixels[std::size_t{50} * 200 + 100] & kColours) != (seen->pixels[0] & kColours) && (seen->pixels[0] & kColours) != 0x808080));
    }
    hears();
    expect(!window.gone() && desk.person.sees(window.number()).has_value()) << "it is there when the card draws no more";
}};

UTest Vulkan__NothingWaitsForAWindowThatIsGone{"Vulkan.NothingWaitsForAWindowThatIsGone", tag{"vulkan"}, clause{"SAL-VULKAN"}, [] {
    auto desk = std::make_unique<Desk>();
    osal::vulkan::Window window{desk->to, {.title = "a", .name = "a", .width = 64, .height = 64}};
    expect(fatal(window.comes(10s)));
    const auto triangle = drawn_in(window);
    for (int n = 0; n < 4; ++n) expect(fatal(triangle->draw(0)));
    desk->to->end();    // the conversation
    const auto began = std::chrono::steady_clock::now();
    for (int n = 0; n < 8; ++n) triangle->draw(0);
    expect(std::chrono::steady_clock::now() - began < 5s);
}};
