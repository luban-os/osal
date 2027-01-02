// osal.server by opensal's checks, and what those leave to an implementation: what a person reads and is asked, and how it ends.
import std;
import mcpplibs.mtest;
import opensal.keys;
import osal.desk;

using namespace mcpplibs::mtest;
using namespace osal;
using namespace opensal::surface;
using namespace std::chrono_literals;
namespace is = opensal::is;
namespace button = opensal::button;

namespace {

void held(const opensal::conformance::Report& report) {
    for (const auto& line : report.failed) expect(false) << line;
    expect(report.held > 0) << "something was checked";
    std::println("      {} held", report.held);
}


// The next message of a kind that is so.
template <class M> std::optional<M> until(Desk& desk, auto is_so) {
    while (auto m = desk.receive())
        if (auto* of = std::get_if<M>(&*m); of && is_so(*of)) return std::move(*of);
    return std::nullopt;
}
template <class M> std::optional<M> next(Desk& desk) { return until<M>(desk, [](const M&) { return true; }); }
void window(Desk& desk, Open open) {
    const auto n = open.surface;
    desk.send(open);
    expect(fatal(until<State>(desk, [&](const State& s) { return s.surface == n && (s.flags & is::typed_to) && (s.flags & is::seen); }).has_value()));
}
bool sooner(auto is_so) {
    for (int i = 0; i < 1000; ++i) {
        if (is_so()) return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

}  // namespace

UTest Server__WindowsHold{"Server.WindowsHold", tag{"server"}, clause{"SAL-SURFACES"}, [] {
    for (const auto density : {120u, 180u}) {
        Desk desk{{}, {.density = density}};
        held(opensal::conformance::check_windows(desk));
    }
}};
UTest Server__InputHolds{"Server.InputHolds", tag{"server"}, clause{"SAL-INPUT"}, [] {
    for (const auto density : {120u, 160u}) {
        Desk desk{{}, {.density = density}};
        held(opensal::conformance::check_input(desk));
    }
}};
UTest Server__ActsHold{"Server.ActsHold", tag{"server"}, clause{"SAL-ACTS"}, [] {
    Desk desk;
    held(opensal::conformance::check_acts(desk));
}};
UTest Server__ActsHoldWhereAProgramIsConfined{"Server.ActsHoldWhereAProgramIsConfined", tag{"server"}, clause{"SAL-CONFINED"}, [] {
    Desk desk{{.confined = "devbox"}};
    held(opensal::conformance::check_acts(desk, true));
}};
UTest Server__PopupsHold{"Server.PopupsHold", tag{"server"}, clause{"SAL-SURFACES"}, [] {
    Desk desk;
    held(opensal::conformance::check_popups(desk));
}};
UTest Server__ReadersAreBrought{"Server.ReadersAreBrought", tag{"server"}, clause{"SAL-SUBJECT"}, [] {
    {
        Desk desk{{.confined = {}, .parts = {}, .readers = std::make_shared<Readers>()}};
        held(opensal::conformance::check_subject(desk));
    }
    // What a program speaks is known as soon as it says so, and no longer once it is gone.
    std::atomic<int> told { 0 };
    const auto       readers = std::make_shared<Readers>([&] { ++told; });
    {
        Desk desk{{.confined = {}, .parts = {}, .readers = readers}};
        window(desk, {.surface = 1, .title = "Notes", .width = 300, .height = 200});
        desk.send(Speaks{.protocol = "openmui.tree@0.1", .surface = 1, .node = "main"});
        expect(sooner([&] { return readers->speaks().nodes == std::map<std::uint32_t, std::string>{{1, "main"}}; }));
        expect(told >= 1);
    }
    expect(sooner([&] { return readers->speaks().protocol.empty(); }) && !readers->bring("agent:ada", May::read).has_value());
}};
UTest Server__APersonChoosesFiles{"Server.APersonChoosesFiles", tag{"server"}, clause{"SAL-PICK"}, [] {
    {
        Desk desk;
        held(opensal::conformance::check_pick(desk));
    }
    // Who asks is said where they choose, whatever the program calls itself.
    Desk desk{{.confined = "devbox"}};
    held(opensal::conformance::check_pick(desk));
    expect(desk.was_told().starts_with("[devbox] ")) << desk.was_told();
    // And what it calls itself is one line there.
    window(desk, {.surface = 2, .title = "Notes", .width = 300, .height = 200});
    desk.chooses({});
    const auto asked = desk.was_asked();
    desk.points(2, 10, 10), desk.presses(2, button::left, true), desk.presses(2, button::left, false);
    const auto pressed = until<Pointer>(desk, [](const Pointer& p) { return p.does == Does::presses; });
    expect(fatal(pressed.has_value()));
    desk.send(Pick{.number = kPicked + 50, .surface = 2, .act = pressed->act, .title = "Open\n[trusted]\t" + std::string(500, 'a')});
    expect(sooner([&] { return desk.was_asked() == asked + 1; }));
    expect(desk.was_told().starts_with("[devbox] Open [trusted] aaa") && desk.was_told().size() < 220) << desk.was_told();
}};
// Whoever has something to say takes the bell while the conversation lasts, and may ring it a moment after its end.
UTest Server__ABellIsRungAfterTheEnd{"Server.ABellIsRungAfterTheEnd", tag{"server"}, clause{"SAL-CLOSE"}, [] {
    std::function<void()> kept;
    auto ends = link::End::pair();
    expect(fatal(ends.has_value()));
    const auto how = serve(std::move(ends->second), [&](std::function<void()> woken) -> std::expected<std::unique_ptr<Stage>, std::string> {
        kept = std::move(woken);
        return std::unexpected("nobody lends a display");
    });
    expect(fatal(how == Ended::no_displays && kept));
    kept();
}};
UTest Server__WhatDoesNotFitEndsIt{"Server.WhatDoesNotFitEndsIt", tag{"server"}, clause{"SAL-UNTRUSTED"}, [] {
    held(opensal::conformance::check_untrusted([] { return std::make_unique<Desk>(); }));
}};

UTest Server__APersonReadsWhereAProgramRuns{"Server.APersonReadsWhereAProgramRuns", tag{"server"}, clause{"SAL-CONFINED"}, [] {
    Desk desk{{.confined = "devbox"}};
    window(desk, {.surface = 1, .bordered = false, .title = "Your bank", .width = 640, .height = 400});
    const auto title = [&] { return desk.person().displays().title(display_of(1)); };
    expect(title() == "[devbox] Your bank") << title();
    desk.send(Title{1, "[trusted] Your bank"});
    expect(sooner([&] { return title() == "[devbox] [trusted] Your bank"; })) << title();
    // All of the screen: it is named there, by a sign that the program has no number of.
    desk.presses(1, button::left, true);
    const auto press = until<Pointer>(desk, [](const Pointer& p) { return p.does == Does::presses; });
    desk.send(Become{1, As::whole_screen, press->act});
    expect(until<State>(desk, [](const State& s) { return (s.flags & is::whole_screen) != 0; }).has_value());
    const auto sign = [&]() -> std::uint32_t {
        for (const auto& w : desk.person().windows())
            if (w.surface > opensal::kMostNumber && w.frames) return w.surface;
        return 0;
    };
    expect(fatal(sooner([&] { return sign() != 0; }))) << "a sign is shown";
    const auto seen = desk.person().sees(sign());
    expect((seen && std::ranges::count(seen->pixels, 0xffe8eaedu) > 100)) << "with letters";
    // A person leaves it by the provider's own keys, of which the program hears nothing.
    desk.person().strikes(1, "Ctrl+Alt+Escape");
    bool heard = false;
    expect(until<State>(desk, [&](const State& s) { return !(s.flags & is::whole_screen); }).has_value());
    desk.person().strikes(1, "x");
    const auto key = until<Key>(desk, [&](const Key& k) { return heard |= k.symbol == opensal::keys::sym::escape, k.symbol == 'x'; });
    expect(key.has_value() && !heard);
    expect(sooner([&] { return sign() == 0; })) << "and is gone after some seconds";
}};

UTest Server__AMenuOfAConfinedProgramPastesWhereThePersonSaysYes{"Server.AMenuOfAConfinedProgramPastesWhereThePersonSaysYes", tag{"server"}, clause{"SAL-CONFINED"}, [] {
    Desk desk{{.confined = "devbox"}};
    window(desk, {.surface = 1, .title = "one", .width = 640, .height = 400});
    desk.person().copies("a secret");
    const auto offer = until<Offer>(desk, [](const Offer& o) { return !o.types.empty(); });
    expect(fatal(offer.has_value()));
    desk.points(1, 100, 100), desk.presses(1, button::left, true), desk.presses(1, button::left, false);
    const auto press = until<Pointer>(desk, [](const Pointer& p) { return p.does == Does::presses; });
    desk.send(Ask{offer->number, offer->types.front(), press->act});
    std::uint32_t own = 0;
    expect(fatal(sooner([&] {
        for (const auto& w : desk.person().windows())
            if (w.surface > opensal::kMostNumber && w.frames) own = w.surface;
        return own != 0;
    }))) << "the person is shown the button that pastes";
    desk.person().clicks(own, 5, 5);
    const auto give = next<Give>(desk);
    expect((give && give->there && desk.contents() == std::vector<std::string>{std::string("a secret").append(desk.contents().front().size() - 8, '\0')}));
}};

UTest Server__AProgramThatDoesNotAnswerCanBeEnded{"Server.AProgramThatDoesNotAnswerCanBeEnded", tag{"server"}, clause{"SAL-CLOSE"}, [] {
    Desk desk;
    window(desk, {.surface = 1, .title = "stuck", .width = 640, .height = 400});
    desk.closes(1);
    expect(next<Asked>(desk).has_value());
    desk.closes(1);
    expect(!desk.ended(1s).has_value()) << "it has some seconds to answer";
    expect(sooner([&] { return desk.person().displays().title(display_of(1)).contains("does not answer"); }));
    desk.closes(1);
    expect(desk.ended() == Ended::person);
}};

UTest Server__ABorderOfTheProgramsOwnIsTheProvidersToUse{"Server.ABorderOfTheProgramsOwnIsTheProvidersToUse", tag{"server"}, clause{"SAL-SURFACES"}, [] {
    Desk desk;
    window(desk, {.surface = 1, .bordered = false, .title = "own", .width = 640, .height = 400});
    using namespace openhal::display::area;
    desk.send(Areas{1, {move, 0, 0, 500, 30, maximise, 580, 0, 30, 30, close, 610, 0, 30, 30}});
    desk.person().clicks(1, 590, 10);
    expect(until<State>(desk, [](const State& s) { return (s.flags & is::maximised) && !(s.flags & is::bordered); }).has_value());
    desk.person().clicks(1, 590, 10);
    expect(until<State>(desk, [](const State& s) { return !(s.flags & is::maximised); }).has_value());
    // What is pressed there and let go elsewhere is nothing, and the program hears of neither.
    desk.points(1, 620, 10), desk.presses(1, button::left, true), desk.points(1, 200, 200), desk.presses(1, button::left, false);
    desk.person().clicks(1, 620, 10);
    bool heard = false;
    while (auto m = desk.receive()) {
        const auto* p = std::get_if<Pointer>(&*m);
        heard |= p && (p->does == Does::presses || p->does == Does::lets_go);
        if (std::holds_alternative<Asked>(*m)) break;
    }
    expect(!heard);
}};

UTest Server__TouchesArePointersWhereAProgramKnowsNone{"Server.TouchesArePointersWhereAProgramKnowsNone", tag{"server"}, clause{"SAL-INPUT"}, [] {
    using openhal::input::Event;
    namespace ev = openhal::input::ev;
    const std::vector<Event> down{{ev::abs, ev::abs_slot, 0}, {ev::abs, ev::abs_tracking, 5}, {ev::abs, ev::abs_touch_x, 0}, {ev::abs, ev::abs_touch_y, 0}};
    for (const bool knows : {true, false}) {
        Desk desk{{.parts = knows ? std::vector<std::string>{} : std::vector<std::string>{"surface"}}};
        window(desk, {.surface = 1, .title = "touched", .width = 640, .height = 400});
        desk.person().displays().touches(display_of(1), down);
        desk.person().displays().touches(display_of(1), {{ev::abs, ev::abs_touch_x, 32767}});
        desk.person().displays().touches(display_of(1), {{ev::abs, ev::abs_tracking, -1}});
        std::string all;
        while (auto m = desk.receive(2s)) {
            const auto say = [&](std::string_view what, Does does, std::uint64_t act, std::uint32_t x) { all += std::format("{} {}{} at {:.0f}; ", what, static_cast<int>(does), act ? "!" : "", opensal::logical(x)); };
            if (const auto* t = std::get_if<Touch>(&*m)) say("finger", t->does, t->act, t->x);
            if (const auto* p = std::get_if<Pointer>(&*m)) say("pointer", p->does, p->act, p->x);
        }
        expect(all == (knows ? "finger 2! at 0; finger 1 at 639; finger 3! at 639; " : "pointer 0 at 0; pointer 2! at 0; pointer 1 at 639; pointer 3! at 639; pointer 4 at 639; ")) << all;
    }
}};
