// A program that is shown elsewhere while it runs (opensal §3.9): by opensal's check, a thousand times, and where a place is gone, lacks
// something or cannot be had.
import std;
import mcpplibs.mtest;
import osal.desk;

using namespace mcpplibs::mtest;
using namespace osal;
using namespace opensal::surface;
using namespace std::chrono_literals;
namespace is = opensal::is;
namespace button = opensal::button;

namespace {

constexpr std::string_view kText = "text/plain;charset=utf-8";

template <class M> std::optional<M> until(Desk& desk, auto is_so) {
    while (auto m = desk.receive())
        if (auto* of = std::get_if<M>(&*m); of && is_so(*of)) return std::move(*of);
    return std::nullopt;
}
bool sooner(auto is_so) {
    for (int i = 0; i < 1000; ++i) {
        if (is_so()) return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

// Displays that are another's, but for what a test has of them: a part they lack, their end, and what they were told.
struct Told {
    std::mutex                    mutex;
    std::vector<display::Message> all;
    std::vector<std::string>      pictures;    // what the memory held that came with each `memory`
    std::string                   lacks;
    std::atomic<bool>             over { false }, unseen { false };    // `unseen`: that a frame was shown is not said
    std::function<void()>         woken;
};
class Through final : public Stage {
public:
    Through(std::unique_ptr<Stage> to, std::shared_ptr<Told> told) : to_{std::move(to)}, told_{std::move(told)} {}
    std::vector<std::string> parts() const override {
        auto all = to_->parts();
        std::erase(all, told_->lacks);
        return all;
    }
    std::uint64_t memory_unit() const override { return to_->memory_unit(); }
    bool say(const display::Message& message, std::span<const link::Held> handles) override {
        {
            const std::lock_guard held{told_->mutex};
            told_->all.push_back(message);
            if (const auto* m = std::get_if<provider::Memory>(&message)) {
                const auto seen = link::Shared::map(handles[0], m->bytes, false);
                const auto bytes = seen ? (*seen)->bytes().first(16) : std::span<std::byte>{};
                told_->pictures.emplace_back(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            }
        }
        return to_->say(message, handles);
    }
    std::optional<display::Message> hear(std::vector<link::Held>& handles) override {
        while (!told_->over) {
            auto said = to_->hear(handles);
            if (!said || !told_->unseen || !std::holds_alternative<display::Shown>(*said)) return said;
        }
        return std::nullopt;
    }
    bool over() const override { return told_->over || to_->over(); }

private:
    std::unique_ptr<Stage> to_;
    std::shared_ptr<Told>  told_;
};
Raise through(Raise to, std::shared_ptr<Told> told) {
    return [to = std::move(to), told](std::function<void()> woken) -> std::expected<std::unique_ptr<Stage>, std::string> {
        told->woken = woken;
        return to(woken).transform([&](std::unique_ptr<Stage> stage) -> std::unique_ptr<Stage> { return std::make_unique<Through>(std::move(stage), told); });
    };
}

// The program of the thousand changes: one window, what it was last told of it, and the pictures it draws there.
struct Program {
    Desk&                     desk;
    State                     state;
    std::uint64_t             frame { 0 };
    std::uint32_t             memory { 0 }, wide { 0 }, high { 0 };
    std::span<std::byte>      pixels;
    std::vector<Message>      heard;

    // What comes, until this is so of it.
    template <class M> std::optional<M> until(auto is_so) {
        while (auto m = desk.receive()) {
            heard.push_back(*m);
            if (const auto* s = std::get_if<State>(&*m)) state = *s;
            if (const auto* of = std::get_if<M>(&*m); of && is_so(*of)) return *of;
        }
        return std::nullopt;
    }
    // Whether a frame has its answer, now or soon.
    bool answered(std::uint64_t number) {
        const auto is = [&](const Shown& s) { return s.number == number; };
        return std::ranges::any_of(heard, [&](const Message& m) { const auto* s = std::get_if<Shown>(&m); return s && is(*s); }) || until<Shown>(is).has_value();
    }
    std::uint64_t draws(std::uint32_t colour) {
        if (wide != state.wide || high != state.high) {
            if (memory) desk.send(provider::Forget{memory});
            wide = state.wide, high = state.high;
            const auto unit = link::Shared::unit(), bytes = (std::uint64_t{wide} * high * 4 + unit - 1) / unit * unit;
            pixels = desk.memory(bytes);
            desk.send(provider::Memory{++memory, bytes});
        }
        for (std::size_t i = 0; i < std::size_t{wide} * high; ++i) std::memcpy(pixels.data() + i * 4, &colour, 4);
        desk.send(Frame{1, ++frame, state.size, memory, 0, wide * 4, wide, high, {}});
        return frame;
    }
};

}  // namespace

UTest Elsewhere__TheRulesHold{"Elsewhere.TheRulesHold", tag{"server"}, clause{"SAL-ELSEWHERE"}, [] {
    for (const std::string confined : {"", "devbox"}) {
        Desk desk{{.confined = confined, .parts = {}, .readers = {}, .showing = std::make_shared<Showing>()}};
        const auto report = opensal::conformance::check_elsewhere(desk);
        for (const auto& line : report.failed) expect(false) << line;
        expect(report.held > 12) << report.held;
    }
}};
// And those of a program that stays where it is, where it might be shown elsewhere.
UTest Elsewhere__TheOthersHoldAsWell{"Elsewhere.TheOthersHoldAsWell", tag{"server"}, clause{"SAL-ELSEWHERE"}, [] {
    const auto held = [](const opensal::conformance::Report& report) {
        for (const auto& line : report.failed) expect(false) << line;
        expect(report.held > 0);
    };
    const auto manner = [] { return Manner{.confined = {}, .parts = {}, .readers = {}, .showing = std::make_shared<Showing>()}; };
    { Desk desk{manner()}; held(opensal::conformance::check_windows(desk)); }
    { Desk desk{manner()}; held(opensal::conformance::check_input(desk)); }
    { Desk desk{manner()}; held(opensal::conformance::check_acts(desk)); }
    { Desk desk{manner()}; held(opensal::conformance::check_popups(desk)); }
    { Desk desk{manner()}; held(opensal::conformance::check_pick(desk)); }
    held(opensal::conformance::check_untrusted([&] { return std::make_unique<Desk>(manner()); }));
}};

UTest Elsewhere__AThousandTimes{"Elsewhere.AThousandTimes", tag{"server"}, clause{"SAL-ELSEWHERE"}, [] {
    // The second place has another density: the program draws anew there and back, and between two of one density it does not.
    for (const auto density : {180u, 120u}) {
        const Headless::Options here{.paced = false}, there{.density = density, .paced = false};
        Desk    desk{{.confined = {}, .parts = {}, .readers = {}, .showing = std::make_shared<Showing>()}, here, there};
        Program program{desk};
        desk.send(Open{.surface = 1, .title = "goes about", .width = 64, .height = 48});
        expect(fatal(program.until<State>([](const State& s) { return (s.flags & is::seen) && (s.flags & is::typed_to); }).has_value()));
        auto last = program.draws(0xff000000);
        const int  times = 1000;
        const auto began = std::chrono::steady_clock::now();
        int  drawn = 0, wrong = 0;
        for (int i = 1; i <= times && wrong == 0; ++i) {
            const auto fails = [&](std::string_view what) { ++wrong, expect(false) << std::format("{} at the change {} between 120 and {}", what, i, density); };
            // A key is held, or a button, or a frame waits, while it goes.
            if (i % 3 != 2 && !program.answered(last)) fails("a frame had no answer");
            if (i % 3 == 0) desk.types(1, 30, true);
            if (i % 3 == 1) desk.points(1, 5, 5), desk.presses(1, button::left, true);
            if (i % 3 == 0 && !program.until<Key>([](const Key& k) { return k.press == Press::down; })) fails("a key was lost");
            if (i % 3 == 1 && !program.until<Pointer>([](const Pointer& p) { return p.does == Does::presses; })) fails("a button was lost");
            const auto size = program.state.size;
            const auto waits = !std::ranges::any_of(program.heard, [&](const Message& m) { const auto* s = std::get_if<Shown>(&m); return s && s->number == last; });
            program.heard.clear();
            if (!desk.goes(true)) { fails("it went nowhere"); break; }
            if (!program.until<State>([](const State& s) { return !(s.flags & is::seen); })) fails("it was not told that nobody sees it");
            if (!program.until<State>([](const State& s) { return (s.flags & is::seen) && (s.flags & is::typed_to); })) fails("it was not seen again");
            const auto count = [&]<class M>(std::type_identity<M>, auto is_so) { return std::ranges::count_if(program.heard, [&](const Message& m) { const auto* of = std::get_if<M>(&m); return of && is_so(*of); }); };
            if (i % 3 == 0 && count(std::type_identity<Key>{}, [](const Key& k) { return k.press == Press::up && k.code == 30; }) != 1) fails("a key was not let go once");
            if (i % 3 == 1 && count(std::type_identity<Pointer>{}, [](const Pointer& p) { return p.does == Does::lets_go; }) != 1) fails("a button was not let go once");
            if (i % 3 == 1 && count(std::type_identity<Pointer>{}, [](const Pointer& p) { return p.does == Does::leaves; }) != 1) fails("the pointer did not leave once");
            if ((program.state.size != size) != (density != 120)) fails("its size has the wrong number");
            if (program.state.density != (i % 2 ? density : 120)) fails("its density is another place's");

            // What was drawn is there, without the program where the size is the same; and what is drawn next comes after it.
            const auto shows = [&](std::uint32_t colour) {
                return sooner([&] {
                    const auto seen = desk.person().sees(1);
                    return seen && seen->width == program.state.wide && !seen->pixels.empty() && seen->pixels.back() == colour;
                });
            };
            if (program.state.size == size && !shows(0xff000000 | static_cast<std::uint32_t>(drawn))) fails("the last frame is not there");
            if (waits && !program.answered(last)) fails("a frame that waited had no answer");
            drawn = i;
            last = program.draws(0xff000000 | static_cast<std::uint32_t>(i));
            if (i % 50 == 0) {
                if (!shows(0xff000000 | static_cast<std::uint32_t>(i))) fails("what is drawn there is not seen");
                // The clipboard is that place's, both ways.
                const auto words = std::format("copied at {}", i);
                desk.copies(std::string(kText), words);
                desk.types(1, 30, true), desk.types(1, 30, false);
                const auto key = program.until<Key>([](const Key& k) { return k.press == Press::down; });
                if (!key) { fails("a key was lost"); break; }
                // What was copied there an earlier time may be offered first.
                bool given = false;
                for (int tries = 0; tries < 3 && !given; ++tries) {
                    const auto offered = std::ranges::find_if(program.heard | std::views::reverse, [](const Message& m) { return std::holds_alternative<Offer>(m); });
                    const auto offer = tries == 0 && offered != program.heard.rend() ? std::optional(std::get<Offer>(*offered)) : program.until<Offer>([](const Offer& o) { return !o.types.empty(); });
                    if (!offer) break;
                    desk.send(Ask{offer->number, std::string(kText), key->act});
                    const auto give = program.until<Give>([&](const Give& g) { return g.number == offer->number; });
                    given = give && give->there && desk.contents().front().starts_with(words);
                }
                if (!given) fails("what was copied there is not given");
                desk.send(Offer{.number = 1000u + static_cast<unsigned>(i), .act = key->act, .types = {std::string(kText), "of/the-program"}});
                auto pasted = std::async(std::launch::async, [&] { return sooner([&] { return desk.person().displays().copied().size() == 2; }) ? desk.pastes(std::string(kText)) : std::nullopt; });
                const auto ask = program.until<Ask>([&](const Ask& a) { return a.number == 1000u + static_cast<unsigned>(i); });
                if (ask) desk.gives(ask->number, ask->type, words);
                if (const auto what = pasted.get(); !what || !what->starts_with(words)) fails("what the program copied is not pasted there");
            }
        }
        expect(desk.person().windows().size() == 1);
        std::println("      {} changes between 120 and {}: {}", times, density, std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began));
    }
}};

UTest Elsewhere__APlaceThatIsGoneOrCannotBeHad{"Elsewhere.APlaceThatIsGoneOrCannotBeHad", tag{"server"}, clause{"SAL-ELSEWHERE"}, [] {
    std::promise<std::string> gone;
    const auto showing = std::make_shared<Showing>([&](std::string_view why) { gone.set_value(std::string(why)); });
    Desk       desk{{.confined = {}, .parts = {}, .readers = {}, .showing = showing}};
    Program    program{desk};
    desk.send(Open{.surface = 1, .title = "stays", .width = 64, .height = 48});
    const auto seen = [&] { return program.until<State>([](const State& s) { return (s.flags & is::seen) != 0; }).has_value(); };
    expect(fatal(seen()));
    program.draws(0xff112233);
    // Where another cannot be had, it stays.
    const auto none = showing->upon([](std::function<void()>) -> std::expected<std::unique_ptr<Stage>, std::string> { return std::unexpected("that one is off"); });
    expect((!none && none.error() == "that one is off" && showing->is()));
    expect(program.until<Shown>([](const Shown& s) { return s.when != 0; }).has_value());

    // One that ends by itself: whoever serves is told, the program goes on, and is shown again.
    const auto told = std::make_shared<Told>();
    Headless   away{{.paced = false}};
    expect(showing->upon(through(away.stage(), told)).has_value() && seen());
    told->over = true, told->woken();
    auto why = gone.get_future();
    expect((why.wait_for(10s) == std::future_status::ready && why.get() == "the displays are gone" && !showing->is()));
    expect(program.until<State>([](const State& s) { return !(s.flags & is::seen); }).has_value());
    desk.send(Title{1, "still here"});
    expect(desk.goes(true) && seen() && showing->is());
    expect(sooner([&] { return desk.person().displays().title(display_of(1)) == "still here"; }));
    expect(sooner([&] { const auto sight = desk.person().sees(1); return sight && !sight->pixels.empty() && sight->pixels.front() == 0xff112233; })) << "with its last picture";
    desk.send(Shut{1});
    expect(sooner([&] { return desk.person().windows().empty(); }));
}};
// A frame that is with the displays when the program goes, and whose memory is no more: nobody can show it, and the program may draw on.
UTest Elsewhere__AFrameIsAnsweredWithoutItsMemory{"Elsewhere.AFrameIsAnsweredWithoutItsMemory", tag{"server"}, clause{"SAL-ELSEWHERE"}, [] {
    const auto told    = std::make_shared<Told>();
    const auto showing = std::make_shared<Showing>();
    Headless   first{{.paced = false}}, second{{.paced = false}};
    Desk       desk{{.confined = {}, .parts = {}, .readers = {}, .showing = showing}};
    Program    program{desk};
    expect(showing->upon(through(first.stage(), told)).has_value());
    desk.send(Open{.surface = 1, .title = "draws", .width = 64, .height = 48});
    const auto seen = [&] { return program.until<State>([](const State& s) { return (s.flags & is::seen) != 0; }).has_value(); };
    expect(fatal(seen()));
    expect(program.answered(program.draws(0xff112233)));
    told->unseen = true;
    const auto waits = program.draws(0xff445566);
    expect(sooner([&] { const auto sight = first.sees(1); return sight && !sight->pixels.empty() && sight->pixels.front() == 0xff445566; }));
    desk.send(provider::Forget{program.memory});
    program.wide = 0, program.memory += 1;    // of which it is not to forget one that is no more
    expect(showing->upon(second.stage()).has_value() && program.answered(waits)) << "it waits for a frame that nobody shows";
    expect(seen());
}};

// Displays are one's at a time. Who asks for those it is at stays where it is, and does not wait for itself.
UTest Elsewhere__WhereItIsAlreadyItStays{"Elsewhere.WhereItIsAlreadyItStays", tag{"server"}, clause{"SAL-ELSEWHERE"}, [] {
    const auto showing = std::make_shared<Showing>();
    Headless   there{{.paced = false}};
    Desk       desk{{.confined = {}, .parts = {}, .readers = {}, .showing = showing}};
    Program    program{desk};
    expect(showing->upon(there.stage()).has_value());
    desk.send(Open{.surface = 1, .title = "stays", .width = 64, .height = 48});
    expect(fatal(program.until<State>([](const State& s) { return (s.flags & is::seen) != 0; }).has_value()));
    const auto again = showing->upon(there.stage());
    expect(!again && showing->is()) << "somebody is shown there";
    expect(program.answered(program.draws(0xff112233)) && there.windows().size() == 1);
}};

UTest Elsewhere__AProgramBeginsUnseen{"Elsewhere.AProgramBeginsUnseen", tag{"server"}, clause{"SAL-ELSEWHERE"}, [] {
    const auto showing = std::make_shared<Showing>();
    Headless   person;
    auto       ends = link::End::pair();
    expect(fatal(ends.has_value()));
    auto        serves = std::async(std::launch::async, [end = std::move(ends->second), showing]() mutable { return serve(std::move(end), {}, {.confined = {}, .parts = {}, .readers = {}, .showing = showing}); });
    link::Inbox inbox{ends->first};
    const auto  hears = [&]() -> std::optional<Message> {
        const auto received = inbox.wait(10s);
        const auto message = received ? decode(received->bytes) : std::unexpected(std::string{});
        return message ? std::optional(*message) : std::nullopt;
    };
    const auto hello = hears();
    expect(fatal((hello && std::holds_alternative<provider::Hello>(*hello)))) << "it is not refused";
    expect(std::ranges::contains(std::get<provider::Hello>(*hello).parts, opensal::part::clipboard)) << "and is told of every part";
    ends->first->send(encode(Open{.surface = 1, .title = "unseen", .width = 300, .height = 200}));
    const auto first = hears();
    const auto* state = first ? std::get_if<State>(&*first) : nullptr;
    expect((state && state->wide == 300 && state->high == 200 && !(state->flags & is::seen)));
    expect(showing->upon(person.stage()).has_value());
    expect(sooner([&] { return person.windows().size() == 1; }));
    ends->first.reset();
}};

UTest Elsewhere__WhatAPlaceLacksIsMadeUpFor{"Elsewhere.WhatAPlaceLacksIsMadeUpFor", tag{"server"}, clause{"SAL-ELSEWHERE"}, [] {
    const auto showing = std::make_shared<Showing>();
    Desk       desk{{.confined = {}, .parts = {}, .readers = {}, .showing = showing}};
    Program    program{desk};
    desk.send(Open{.surface = 1, .title = "writes", .width = 64, .height = 48});
    const auto seen = [&] { return program.until<State>([](const State& s) { return (s.flags & is::seen) && (s.flags & is::typed_to); }).has_value(); };
    expect(fatal(seen()));
    // A picture of its own for the pointer and for the window, which it paints over afterwards.
    const auto own = desk.memory(link::Shared::unit());
    const auto paint = [&](std::string_view with) { std::ranges::copy(std::as_bytes(std::span(with)), own.begin()); };
    paint("a small picture!");
    desk.send(provider::Memory{9, link::Shared::unit()});
    desk.send(Cursor{.surface = 1, .memory = 9, .width = 2, .height = 2, .hot_x = 1, .hot_y = 1});
    desk.send(Icon{1, 9, 0, 2});
    desk.send(Limits{1, 32, 24, 0, 0});
    desk.send(Typing{.surface = 1, .wanted = true, .x = 1, .y = 2, .width = 3, .height = 4});
    expect(sooner([&] { return desk.person().displays().wants_text(display_of(1)); }));
    desk.writes(1, "composed", false);
    expect(program.until<Text>([](const Text& t) { return t.text == "composed" && !t.typed; }).has_value());
    paint("something other.");

    const auto told = std::make_shared<Told>();
    told->lacks = "text";
    Headless away{{.paced = false}};
    program.heard.clear();
    expect(showing->upon(through(away.stage(), told)).has_value() && seen());
    expect(std::ranges::any_of(program.heard, [](const Message& m) { const auto* t = std::get_if<Text>(&m); return t && !t->typed && t->text.empty(); })) << "what was being composed is empty";
    {
        const std::lock_guard held{told->mutex};
        const auto had = [&]<class M>(std::type_identity<M>, auto is_so) { return std::ranges::any_of(told->all, [&](const display::Message& m) { const auto* of = std::get_if<M>(&m); return of && is_so(*of); }); };
        expect(had(std::type_identity<display::Set>{}, [](const display::Set& s) { return s.icon != 0 && s.icon_side == 2 && s.least_width == 32 && s.least_height == 24; })) << "its icon and its limits";
        expect(had(std::type_identity<display::Pointer>{}, [](const display::Pointer& p) { return p.memory != 0 && p.width == 2 && p.hot_x == 1; })) << "its pointer";
        expect(had(std::type_identity<display::Typing>{}, [](const display::Typing& t) { return t.wanted && t.x == 1 && t.height == 4; })) << "where its text stands";
        expect(std::ranges::count(told->pictures, "a small picture!") == 2) << "each as it was when it was shown";
    }
    // No input method: the keys write.
    away.keys(1, 42, true), away.keys(1, 30, true), away.keys(1, 30, false), away.keys(1, 42, false);
    const auto text = program.until<Text>([](const Text&) { return true; });
    expect((text && text->typed && text->text == "A"));
    away.keys(1, 29, true), away.keys(1, 46, true), away.keys(1, 46, false), away.keys(1, 29, false), away.keys(1, 48, true), away.keys(1, 48, false);
    const auto next = program.until<Text>([](const Text&) { return true; });
    expect((next && next->text == "b")) << "and not those of a command";
    // A finger that was down there is not meant.
    using openhal::input::Event;
    namespace ev = openhal::input::ev;
    away.displays().touches(display_of(1), {{ev::abs, ev::abs_slot, 0}, {ev::abs, ev::abs_tracking, 5}, {ev::abs, ev::abs_touch_x, 100}, {ev::abs, ev::abs_touch_y, 100}});
    expect(program.until<Touch>([](const Touch& t) { return t.does == Does::presses; }).has_value());
    showing->upon_none();
    expect(program.until<Touch>([](const Touch& t) { return t.does == Does::leaves; }).has_value());
}};
