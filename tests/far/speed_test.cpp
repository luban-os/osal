// How soon what a program draws is seen on another device, and how often, by networks of several kinds.
import std;
import mcpplibs.mtest;
import osal.desk;
import osal.program;

using namespace mcpplibs::mtest;
using namespace osal;
using namespace std::chrono_literals;

namespace {

using Clock = std::chrono::steady_clock;
constexpr std::uint32_t kWide = 1920, kHigh = 1080;

double ms(Clock::duration d) { return std::chrono::duration<double, std::milli>{d}.count(); }

// What a program draws, one picture after another: `at` is which.
struct Draws {
    std::string                                              what;
    std::function<std::vector<std::uint32_t>(Program&, int at)> next;    // makes the picture; what of it is said to have changed
};

// A picture larger than the window, of which a part is seen.
std::vector<std::uint32_t> tall(std::uint32_t high, auto pixel) {
    std::vector<std::uint32_t> all(std::size_t{kWide} * high);
    for (std::uint32_t y = 0; y < high; ++y)
        for (std::uint32_t x = 0; x < kWide; ++x) all[std::size_t{y} * kWide + x] = pixel(x, y);
    return all;
}
void scrolls(Program& p, const std::vector<std::uint32_t>& all, std::uint32_t from) { std::ranges::copy(std::span(all).subspan(std::size_t{from} * kWide, p.picture.size()), p.picture.begin()); }

std::vector<Draws> all_draws() {
    const auto text = std::make_shared<std::vector<std::uint32_t>>(tall(kHigh * 3, [](std::uint32_t x, std::uint32_t y) {
        const auto letter = (y / 18) * 2654435761u ^ (x / 9) * 40503u;
        return y % 18 < 13 && x < 1400 && (letter >> 20) % 5 && (letter * ((y % 18) * 7 + x % 9 + 1) >> 13 & 1) ? 0xffd4d4d4u : 0xff1e1e1eu;
    }));
    const auto photo = std::make_shared<std::vector<std::uint32_t>>(tall(kHigh * 3, [](std::uint32_t x, std::uint32_t y) {
        const auto noise = (x * 2654435761u ^ y * 2246822519u) >> 28;
        const auto shade = [&](double a, double b) { return static_cast<std::uint32_t>(120 + 90 * std::sin(x / a) * std::cos(y / b)) + noise; };
        return 0xff000000 | shade(211, 170) << 16 | shade(173, 233) << 8 | shade(301, 151);
    }));
    return {{"a line that is typed", [text](Program& p, int at) {
                 const auto y = static_cast<std::uint32_t>(at % 40) * 18;
                 std::ranges::copy(std::span(*text).subspan(std::size_t{y + 1080 + static_cast<std::uint32_t>(at % 7) * 18} * kWide, std::size_t{18} * kWide), p.picture.begin() + std::ptrdiff_t{y} * kWide);
                 return std::vector<std::uint32_t>{0, y, kWide, 18};
             }},
            {"text that is scrolled", [text](Program& p, int at) { return scrolls(p, *text, static_cast<std::uint32_t>(at % 40) * 27), std::vector<std::uint32_t>{}; }},
            {"photographs scrolled", [photo](Program& p, int at) { return scrolls(p, *photo, static_cast<std::uint32_t>(at % 40) * 27), std::vector<std::uint32_t>{}; }}};
}

struct Seen { double soon { 0 }, often { 0 }; };    // milliseconds, the median; pictures a second

Seen sees(Network network, const Draws& draws, std::size_t each) {
    Desk desk{{.confined = {}, .parts = {}, .readers = {}, .showing = std::make_shared<Showing>()}, Headless::Options{.paced = false}, network};
    Program program{desk};
    if (!program.opens(kWide, kHigh)) return {};
    int at = 0;
    const auto drawn = [&] { return program.draws(draws.next(program, at++)); };
    for (int i = 0; i < 12; ++i)
        if (!program.shown(drawn())) return {};
    // Until nothing is on its way any more.
    const auto quiet = [&] { do std::this_thread::sleep_for(network.each_way * 2 + 150ms); while (!desk.came().empty()); };
    quiet();
    std::vector<double> soon;
    for (std::size_t i = 0; i < each; ++i) {
        auto changed = draws.next(program, at++);
        const auto began = Clock::now();
        const auto number = program.draws(std::move(changed));
        std::vector<Clock::time_point> came;
        while (came.empty() && Clock::now() - began < 10s) came = desk.came(), std::this_thread::sleep_for(100us);
        if (came.empty() || !program.shown(number)) return {};
        soon.push_back(ms(came.front() - began));
        quiet();
    }
    std::ranges::sort(soon);
    desk.came();
    const auto until = Clock::now() + 2s;
    while (Clock::now() < until)
        if (!program.shown(drawn())) return {};
    std::this_thread::sleep_for(network.each_way * 2 + 100ms);
    const auto came = desk.came();
    return {soon[soon.size() / 2], came.size() < 2 ? 0 : static_cast<double>(came.size() - 1) / (ms(came.back() - came.front()) / 1000)};
}

}  // namespace

UTest Speed__WhatIsDrawnIsSeenSoon{"Speed.WhatIsDrawnIsSeenSoon", tag{"far"}, clause{"SAL-FAR"}, timeout{std::chrono::minutes{5}}, [] {
    const std::vector<std::pair<std::string, Network>> networks{{"1 Gbit/s, 0.5 ms there and back", {.each_way = 250us, .bytes_a_second = 125'000'000, .refresh = 120'000}},
                                                                {"400 Mbit/s, 5 ms", {.each_way = 2500us, .bytes_a_second = 50'000'000, .refresh = 120'000}},
                                                                {"50 Mbit/s, 30 ms", {.each_way = 15ms, .bytes_a_second = 6'250'000, .refresh = 120'000}},
                                                                {"20 Mbit/s, 150 ms", {.each_way = 75ms, .bytes_a_second = 2'500'000, .refresh = 120'000}}};
    for (const auto& draws : all_draws())
        for (const auto& [name, network] : networks) {
            const auto seen = sees(network, draws, 7);
            std::println("      {:<24} {:<34} {:7.1f} ms {:7.1f} a second", draws.what, name, seen.soon, seen.often);
            expect(seen.often > 0) << draws.what << name;
        }
}};
