// osal.screen: the surfaces of a program upon one display in memory, which stands for a machine's monitor.
import std;
import mcpplibs.mtest;
import openhal.display.headless;
import opensal.keys;
import osal.client;
import osal.screen;
import osal.server;

using namespace mcpplibs::mtest;
using namespace osal;
using namespace opensal::surface;
using namespace std::chrono_literals;
using openhal::input::Event;
namespace ev = openhal::input::ev;
namespace is = opensal::is;

namespace {

constexpr std::uint32_t kMonitor = 3, kWide = 400, kHigh = 300;
constexpr std::uint32_t kRed = 0xffff0000, kGreen = 0xff00ff00, kBlue = 0xff0000ff, kEdge = 0xff80868b;

// A monitor and the person before it; a program and its windows.
struct Machine {
    display::Headless                         monitor;
    std::jthread                              provides, serves;
    std::shared_ptr<client::Surfaces>         program;
    std::vector<Message>                      heard;

    explicit Machine(std::uint32_t density = 120) : monitor{{.displays = {{.name = "a monitor", .modes = {{kWide, kHigh, 60000}, {320, 200, 60000}}, .density = density}}}} {
        auto below = link::End::pair(), above = link::End::pair();
        expect(fatal(below && above));
        provides = std::jthread{[this, end = std::move(below->second)]() mutable { display::serve(std::move(end), monitor); }};
        serves = std::jthread{[end = std::move(above->second), to = std::move(below->first)]() mutable { serve(std::move(end), upon_one(provided_by({std::move(to), nullptr}))); }};
        auto met = client::Surfaces::at({std::move(above->first), nullptr});
        expect(fatal(met.has_value())) << (met ? "" : met.error());
        program = *std::move(met);
    }
    ~Machine() { program.reset(); }

    // What is said until something is so; the windows hear it.
    bool until(std::initializer_list<client::Window*> windows, auto is_so) {
        const auto end = std::chrono::steady_clock::now() + 10s;
        while (!is_so()) {
            if (std::chrono::steady_clock::now() > end) return false;
            const auto m = program->wait(50ms);
            if (!m) continue;
            for (auto* w : windows) w->hear(*m);
            heard.push_back(*m);
        }
        return true;
    }
    // Draws one in a colour, and waits until it is seen.
    bool draw(client::Window& w, std::uint32_t colour, std::vector<opensal::Rect> changed = {}) {
        std::optional<client::Canvas> canvas;
        if (!until({&w}, [&] { return (canvas = w.next()).has_value(); })) return false;
        for (std::uint32_t y = 0; y < canvas->height; ++y) std::fill_n(canvas->row(y), canvas->width, colour);
        w.show(std::move(changed));
        return until({&w}, [&] { return w.next().has_value(); });
    }
    std::uint32_t pixel(std::uint32_t x, std::uint32_t y) const {
        const auto seen = monitor.sees(kMonitor);
        return seen ? seen->pixels[std::size_t{y} * seen->width + x] : 0;
    }
    bool sooner(auto is_so) {
        for (int i = 0; i < 500; ++i) {
            if (is_so()) return true;
            std::this_thread::sleep_for(10ms);
        }
        return false;
    }
    void points(std::uint32_t x, std::uint32_t y) { monitor.points(kMonitor, (x * 32767 + kWide - 2) / (kWide - 1), (y * 32767 + kHigh - 2) / (kHigh - 1)); }
    void clicks(std::uint32_t x, std::uint32_t y) {
        points(x, y);
        monitor.presses(kMonitor, {{ev::key, ev::left, 1}}), monitor.presses(kMonitor, {{ev::key, ev::left, 0}});
    }
    void keys(std::initializer_list<std::uint16_t> codes) {
        for (const auto c : codes) monitor.types(kMonitor, {{ev::key, c, 1}});
        for (const auto c : codes) monitor.types(kMonitor, {{ev::key, c, 0}});
    }
    template <class M> std::optional<M> last(auto is_so) {
        for (const auto& m : heard | std::views::reverse)
            if (const auto* of = std::get_if<M>(&m); of && is_so(*of)) return *of;
        return std::nullopt;
    }
};

}  // namespace

UTest Screen__AWindowHasTheScreen{"Screen.AWindowHasTheScreen", tag{"screen"}, clause{"SAL-SCREEN"}, [] {
    Machine m{180};
    client::Window w{m.program, Open{.title = "one", .width = 100, .height = 100}};
    expect(fatal(m.until({&w}, [&] { return (w.state().flags & (is::seen | is::typed_to)) == (is::seen | is::typed_to); })));
    expect(w.state().wide == kWide && w.state().high == kHigh && w.state().density == 180u && w.state().width == 267u);
    expect(m.draw(w, kRed));
    expect(m.pixel(0, 0) == kRed && m.pixel(kWide - 1, kHigh - 1) == kRed);
    // A part of it, and what else the memory holds is not looked at.
    expect(m.draw(w, kBlue, {{10, 10, 5, 5}}));
    expect(m.pixel(12, 12) == kBlue && m.pixel(20, 20) == kRed);
    // Another takes its place, and gives it back.
    {
        client::Window two{m.program, Open{.title = "two", .width = 100, .height = 100}};
        expect(m.until({&two, &w}, [&] { return (two.state().flags & is::typed_to) && !(w.state().flags & is::typed_to); }));
        expect(m.draw(two, kGreen) && m.pixel(12, 12) == kGreen);
        m.keys({56, 15});    // Alt and Tab
        expect(m.until({&two, &w}, [&] { return (w.state().flags & is::typed_to) != 0; }));
        expect(m.sooner([&] { return m.pixel(12, 12) == kBlue; })) << "the other is before it";
    }
    expect(m.until({&w}, [&] { return m.sooner([&] { return m.pixel(12, 12) == kBlue; }); }));
}};

UTest Screen__WhatIsOfAWindowLiesUponIt{"Screen.WhatIsOfAWindowLiesUponIt", tag{"screen"}, clause{"SAL-SCREEN"}, [] {
    Machine m;
    client::Window w{m.program, Open{.title = "one", .width = 100, .height = 100}};
    expect(fatal(m.draw(w, kRed)));
    client::Window dialog{m.program, Open{.of = w.number(), .modal = true, .title = "a dialog", .width = 100, .height = 80}};
    expect(m.draw(dialog, kGreen));
    // In the middle, with an edge round it.
    expect(m.pixel(200, 150) == kGreen && m.pixel(150, 110) == kGreen && m.pixel(149, 150) == kEdge && m.pixel(250, 150) == kEdge && m.pixel(148, 150) == kRed);
    // The window beneath hears of nothing until it is done.
    m.clicks(5, 5), m.clicks(200, 150);
    expect(m.until({&w, &dialog}, [&] { return m.last<Pointer>([](const Pointer& p) { return p.does == Does::lets_go; }).has_value(); }));
    expect(!m.last<Pointer>([&](const Pointer& p) { return p.surface == w.number() && p.does == Does::presses; }));
    // A menu near the lower edge opens upwards, and is seen through where it is half opaque.
    const auto press = m.last<Pointer>([](const Pointer& p) { return p.does == Does::presses; });
    expect((press && press->surface == dialog.number() && std::abs(opensal::logical(press->x) - 50) < 1 && std::abs(opensal::logical(press->y) - 40) < 1));
    {
        client::Window menu{m.program, Pop{.of = dialog.number(), .x = 0, .y = 60, .wide = 50, .high = 20, .side = opensal::Side::below, .takes = Takes::keys, .width = 60, .height = 100}};
        expect(m.draw(menu, 0x80008000));
        expect(m.pixel(155, 172) == kGreen) << "below there was no room";
        const auto through = m.pixel(155, 115);
        expect((through >> 8 & 255) > 250 && (through >> 16 & 255) == 0u) << std::format("{:08x}", through);
        expect(m.until({&menu, &dialog}, [&] { return (menu.state().flags & is::typed_to) != 0; }));
        m.clicks(230, 180);
        expect(m.until({&menu, &dialog, &w}, [&] { return menu.gone().has_value(); })) << "a person pressed elsewhere";
    }
    expect(m.sooner([&] { return m.pixel(155, 105) == kRed; }));
}};

UTest Screen__KeysWriteWhereTextIsWanted{"Screen.KeysWriteWhereTextIsWanted", tag{"screen"}, clause{"SAL-SCREEN"}, [] {
    Machine m;
    client::Window w{m.program, Open{.title = "one", .width = 100, .height = 100}};
    expect(fatal(m.draw(w, kRed)));
    expect(m.program->does(opensal::part::text));
    m.keys({30});
    expect(m.until({&w}, [&] { return m.last<Key>([](const Key& k) { return k.press == Press::up; }).has_value(); }));
    expect(!m.last<Text>([](const Text&) { return true; }));
    m.program->say(Typing{.surface = w.number(), .wanted = true});
    m.program->say(Title{w.number(), "heard"});
    std::this_thread::sleep_for(50ms);
    m.keys({42, 30}), m.keys({48}), m.keys({28}), m.keys({29, 46}), m.keys({2});
    expect(m.until({&w}, [&] { return m.last<Text>([](const Text& t) { return t.text == "1"; }).has_value(); }));
    std::string all;
    for (const auto& each : m.heard)
        if (const auto* t = std::get_if<Text>(&each)) all += t->text;
    expect(all == "Ab1") << all;
}};

UTest Screen__APointerIsDrawnAndAFingerTouches{"Screen.APointerIsDrawnAndAFingerTouches", tag{"screen"}, clause{"SAL-SCREEN"}, [] {
    Machine m;
    client::Window w{m.program, Open{.title = "one", .width = 100, .height = 100}};
    expect(fatal(m.draw(w, kRed)));
    m.points(40, 30);
    expect(m.until({&w}, [&] { return m.last<Pointer>([](const Pointer& p) { return std::abs(opensal::logical(p.x) - 40) < 1; }).has_value(); }));
    // It is held, and its motion told alone.
    m.clicks(40, 30);
    expect(m.until({&w}, [&] { return m.last<Pointer>([](const Pointer& p) { return p.does == Does::lets_go; }).has_value(); }));
    m.program->say(Hold{w.number(), true, false, m.last<Pointer>([](const Pointer& p) { return p.act != 0; })->act});
    expect(m.until({&w}, [&] { return (w.state().flags & is::pointer_held) != 0; }));
    m.heard.clear();
    m.monitor.presses(kMonitor, {{ev::rel, ev::rel_x, 7}, {ev::rel, ev::rel_y, -3}});
    expect(m.until({&w}, [&] { return m.last<Moved>([](const Moved&) { return true; }).has_value(); }));
    const auto moved = m.last<Moved>([](const Moved&) { return true; });
    expect((opensal::logical(moved->right) == 7 && opensal::logical(moved->down) == -3));
    expect(!m.last<Pointer>([](const Pointer& p) { return p.does == Does::moves; }));
    m.monitor.touches(kMonitor, {{ev::abs, ev::abs_slot, 0}, {ev::abs, ev::abs_tracking, 1}, {ev::abs, ev::abs_touch_x, 32767}, {ev::abs, ev::abs_touch_y, 0}});
    m.monitor.touches(kMonitor, {{ev::abs, ev::abs_tracking, -1}});
    expect(m.until({&w}, [&] { return m.last<Touch>([](const Touch& t) { return t.does == Does::lets_go; }).has_value(); }));
    const auto touch = m.last<Touch>([](const Touch& t) { return t.does == Does::presses; });
    expect((touch && std::abs(opensal::logical(touch->x) - (kWide - 1)) < 1));
}};
