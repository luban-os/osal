// A program whose windows are on another device (opensal §10): every rule of opensal's holds there as here, over a stream.
import std;
import mcpplibs.mtest;
import osal.desk;
import osal.program;

using namespace mcpplibs::mtest;
using namespace osal;
using namespace opensal::surface;
using namespace std::chrono_literals;
namespace is = opensal::is;

namespace {

Manner manner(const std::string& confined = {}) { return {.confined = confined, .parts = {}, .readers = {}, .showing = std::make_shared<Showing>()}; }
void held(const opensal::conformance::Report& report) {
    for (const auto& line : report.failed) expect(false) << line;
    expect(report.held > 0) << report.held;
}
Desk far_away(Network network = {.each_way = 2ms}) { return Desk{manner(), Headless::Options{}, network}; }

}  // namespace

UTest Far__ItsWindowsAreWindows{"Far.ItsWindowsAreWindows", tag{"far"}, clause{"SAL-FAR"}, [] {
    auto desk = far_away();
    held(opensal::conformance::check_windows(desk));
}};
UTest Far__WhatAPersonDoesArrives{"Far.WhatAPersonDoesArrives", tag{"far"}, clause{"SAL-FAR"}, [] {
    auto desk = far_away();
    held(opensal::conformance::check_input(desk));
}};
UTest Far__APersonsActCounts{"Far.APersonsActCounts", tag{"far"}, clause{"SAL-FAR"}, [] {
    auto desk = far_away();
    held(opensal::conformance::check_acts(desk));
}};
UTest Far__PopupsAreBesideTheirWindow{"Far.PopupsAreBesideTheirWindow", tag{"far"}, clause{"SAL-FAR"}, [] {
    auto desk = far_away();
    held(opensal::conformance::check_popups(desk));
}};
// Whatever a program says, and whatever comes over the stream, breaks nobody but itself.
UTest Far__APersonChoosesFilesOfTheirDevice{"Far.APersonChoosesFilesOfTheirDevice", tag{"far"}, clause{"SAL-PICK"}, [] {
    Desk desk{{}, Headless::Options{}, Network{.each_way = 4ms}};
    held(opensal::conformance::check_pick(desk));
    expect(desk.was_asked() >= 1);
}};
UTest Far__WhatIsSaidIsNotBelieved{"Far.WhatIsSaidIsNotBelieved", tag{"far"}, clause{"SAL-FAR"}, [] {
    held(opensal::conformance::check_untrusted([] { return std::make_unique<Desk>(manner(), Headless::Options{}, Network{.each_way = 1ms}); }));
}};

// What a person sees there is what was drawn, pixel for pixel, whatever of it moved or changed on the way.
UTest Far__WhatIsSeenIsWhatWasDrawn{"Far.WhatIsSeenIsWhatWasDrawn", tag{"far"}, clause{"SAL-FAR"}, timeout{std::chrono::minutes{3}}, [] {
    auto    desk = far_away({.each_way = 3ms, .bytes_a_second = 40'000'000});
    Program program{desk};
    expect(fatal(program.opens(640, 480)));
    std::mt19937 random{20261231};
    program.lines(0);
    expect(fatal(program.shown(program.draws()).has_value()));
    std::uint32_t from = 0;
    for (int i = 0; i < 150; ++i) {
        std::vector<std::uint32_t> changed;
        switch (i % 5) {
            case 0: from += random() % 200, program.lines(from); break;                      // down
            case 1: from -= std::min<std::uint32_t>(from, random() % 90), program.lines(from); break;    // and up
            case 2: {                                                                       // a little of it, and it is said where
                const std::uint32_t x = random() % 600, y = random() % 440, w = 1 + random() % 40, h = 1 + random() % 40;
                for (auto r = y; r < y + h; ++r) std::fill_n(program.picture.begin() + static_cast<std::ptrdiff_t>(r * 640 + x), w, 0xff000000 | random());
                changed = {x, y, w, h};
                break;
            }
            case 3: for (auto& p : program.picture) p = 0xff000000 | random(); break;        // all of it
            default: break;                                                                 // nothing
        }
        if (!program.shown(program.draws(std::move(changed)))) {
            expect(false) << "a frame had no answer" << i;
            return;
        }
        if (i % 10 >= 5 && !program.seen()) {
            expect(false) << "what is seen is not what was drawn" << i;
            return;
        }
    }
    expect(program.seen());
}};

// The stream breaks: the program goes on, the window stays there, and shows what is drawn once there is a stream again.
UTest Far__AStreamThatBreaksIsMended{"Far.AStreamThatBreaksIsMended", tag{"far"}, clause{"SAL-FAR"}, timeout{std::chrono::minutes{3}}, [] {
    auto    desk = far_away();
    Program program{desk};
    expect(fatal(program.opens(320, 200)));
    for (int i = 0; i < 20; ++i) {
        program.lines(static_cast<std::uint32_t>(i) * 7);
        expect(fatal(program.shown(program.draws()).has_value())) << i;
        expect(program.seen()) << "before it broke" << i;
        // A key is held while it does.
        desk.types(1, 30, true);
        expect(program.until<Key>([](const Key& k) { return k.press == Press::down; }).has_value()) << i;
        desk.breaks();
        expect(program.until<Key>([](const Key& k) { return k.press == Press::up && k.act == 0; }).has_value()) << "it is let go" << i;
        if (program.state.flags & is::seen) expect(program.until<State>([](const State& s) { return !(s.flags & is::seen); }).has_value()) << "nobody sees it" << i;
        const auto windows = desk.person().windows();
        expect(windows.size() == 1u) << "the window stays there" << windows.size();
        desk.types(1, 30, false);
        expect(fatal(desk.mends())) << i;
        expect(program.until<State>([](const State& s) { return (s.flags & is::seen) != 0; }).has_value()) << i;
        // What was drawn last is there again without the program.
        expect(program.seen()) << "after it was mended" << i;
    }
    expect(!desk.ended(0s).has_value());
}};

// Another stream takes the place of one that has not broken, as where nobody can tell whether it has: whoever has the relay is told of no
// break, for they would bring one more, and what a person does arrives at once.
UTest Far__AnotherStreamTakesThePlaceOfOneThatHolds{"Far.AnotherStreamTakesThePlaceOfOneThatHolds", tag{"far"}, clause{"SAL-FAR"}, [] {
    auto    desk = far_away();
    Program program{desk};
    expect(fatal(program.opens(320, 200)));
    for (int i = 0; i < 10; ++i) {
        program.lines(static_cast<std::uint32_t>(i) * 7);
        expect(fatal(program.shown(program.draws()).has_value())) << i;
        expect(fatal(desk.mends())) << i;
        expect(program.seen()) << i;
        desk.types(1, 30, true), desk.types(1, 30, false);
        expect(program.until<Key>([](const Key& k) { return k.press == Press::down; }).has_value()) << i;
    }
    expect(desk.told() == 0) << desk.told();
    desk.breaks();
    for (int i = 0; i < 100 && desk.told() == 0; ++i) std::this_thread::sleep_for(10ms);
    expect(desk.told() == 1) << desk.told();
}};
