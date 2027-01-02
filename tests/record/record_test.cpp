// What a program and who shows it said is written down, and said again to another: it does the same, and nothing a person wrote is in it.
import std;
import mcpplibs.mtest;
import openhal.link;
import openhal.provider;
import opensal;
import opensal.surface;
import osal.client;
import osal.headless;
import osal.record;
import osal.server;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;
using namespace opensal::surface;
namespace link = openhal::link;

namespace {

// A program whose picture is all that happened to it: as many lines as letters were written, a mark where it was pressed last, and its
// colour by how many files it was given. It ends when it is closed.
void program(std::shared_ptr<link::End> end, std::uint32_t ground = 0xff203040) {
    auto to = osal::client::Surfaces::at({std::move(end), nullptr});
    if (!to) return;
    osal::client::Window window{*to, {.title = "A letter to Ada", .name = "a-letter", .width = 320, .height = 200}};
    (*to)->say(Typing{.surface = window.number(), .wanted = true});
    std::uint32_t letters = 0, files = 0, x = 0, y = 0;
    bool          owes = true;
    while (!(*to)->over() && !window.gone()) {
        if (owes && window.ready() && window.state().size) {
            if (auto canvas = window.next()) {
                for (std::uint32_t row = 0; row < canvas->height; ++row)
                    std::fill_n(canvas->row(row), canvas->width, row < letters * 2 ? 0xffd0d0d0 : ground + files * 0x101010);
                for (std::uint32_t row = y; row < std::min(y + 8, canvas->height); ++row)
                    for (std::uint32_t column = x; column < std::min(x + 8, canvas->width); ++column) canvas->row(row)[column] = 0xffff4040;
                window.show(), owes = false;
            }
        }
        std::vector<link::Held> handles;
        const auto              message = (*to)->wait(50ms, &handles);
        if (!message) continue;
        window.hear(*message);
        if (const auto* text = std::get_if<Text>(&*message); text && text->typed) letters += static_cast<std::uint32_t>(std::ranges::count_if(text->text, [](char c) { return (static_cast<unsigned char>(c) & 0xc0) != 0x80; })), owes = true;
        if (const auto* pressed = std::get_if<Pointer>(&*message); pressed && pressed->does == Does::presses) x = static_cast<std::uint32_t>(opensal::logical(pressed->x)), y = static_cast<std::uint32_t>(opensal::logical(pressed->y)), owes = true;
        if (const auto* offer = std::get_if<Offer>(&*message); offer && offer->dropped) (*to)->say(Ask{offer->number, "text/uri-list", 0});
        if (const auto* given = std::get_if<Files>(&*message)) files += static_cast<std::uint32_t>(given->names.size()), owes = true;
        if (std::holds_alternative<State>(*message)) owes = true;
        if (std::holds_alternative<Asked>(*message)) return;
    }
}

struct Picture { std::uint32_t width { 0 }; std::vector<std::uint32_t> pixels; bool operator==(const Picture&) const = default; };

std::filesystem::path in(std::string_view name) { return std::filesystem::temp_directory_path() / std::format("osal-record-{}-{}", std::chrono::steady_clock::now().time_since_epoch().count(), name); }

std::string all_of(const std::filesystem::path& file) {
    std::ifstream bytes{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{bytes}, {}};
}

// A person at it, and what they saw last.
Picture a_person(const std::filesystem::path& file) {
    // What is given to the program, which has it open as long as the person is there.
    struct Given {
        std::filesystem::path at;
        ~Given() { std::error_code ignored; std::filesystem::remove(at, ignored); }
    } const given{in("secret name.txt")};
    std::ofstream{given.at} << "what nobody else reads";
    osal::Headless at;
    auto           ends = link::End::pair(), shows = link::End::pair();
    std::jthread   runs{[end = std::move(ends->first)]() mutable { program(std::move(end)); }};
    std::jthread   serves{[end = std::move(shows->second), &at]() mutable { (void)osal::serve(std::move(end), at.stage()); }};
    auto           recorder = osal::Recorder::between(std::move(ends->second), std::move(shows->first), file);
    expect(fatal(recorder.has_value()));
    const auto until = [](auto is_so) { for (int i = 0; i < 500 && !is_so(); ++i) std::this_thread::sleep_for(10ms); return is_so(); };
    expect(fatal(until([&] { return at.windows().size() == 1 && at.windows()[0].frames > 0; })));
    const auto number = at.windows()[0].surface;
    at.writes(number, "Dear Ada, "), at.strikes(number, "Ctrl+S"), at.clicks(number, 100, 60), at.writes(number, "schön");
    at.drops(number, 40, 40, {given.at});
    Picture seen;
    const auto whole = until([&] {
        if (auto s = at.sees(number)) seen = {s->width, std::move(s->pixels)};
        const auto pixel = [&](std::uint32_t x, std::uint32_t y) { return seen.pixels.empty() ? 0u : seen.pixels[std::size_t{y} * seen.width + x]; };
        return pixel(103, 63) == 0xffff4040 && pixel(5, 29) == 0xffd0d0d0 && pixel(5, 31) == 0xff304050;
    });
    expect(whole) << "the person sees what they did";
    std::this_thread::sleep_for(100ms);    // and looks at it
    at.closes(number);
    runs.join();
    (*recorder)->wait();
    return seen;
}

std::pair<std::expected<void, std::string>, Picture> again(const osal::Session& session, std::uint32_t ground = 0xff203040, std::chrono::nanoseconds patience = 10s) {
    auto         ends = link::End::pair();
    std::jthread runs{[end = std::move(ends->first), ground]() mutable { program(std::move(end), ground); }};
    Picture      last;
    auto         said = osal::say_again(std::move(ends->second), session, {.pace = 4, .patience = patience, .given = [&](const osal::Given& given) { last = {given.width, {given.pixels.begin(), given.pixels.end()}}; }});
    return {std::move(said), std::move(last)};
}

}  // namespace

static UTest Record__WhatHappenedIsSaidAgain{"Record.WhatHappenedIsSaidAgain", tag{"record"}, clause{"SAL-RECORD"}, [] {
    const auto file = in("session");
    const auto seen = a_person(file);
    const auto session = osal::Session::read(file);
    expect(fatal(session.has_value())) << (session ? "" : session.error());
    const auto [said, picture] = again(*session);
    expect(said.has_value()) << (said ? "" : said.error());
    expect(picture == seen) << "the program draws for the session what it drew for the person";

    // Nothing of what was written, of the title, of the file's name or of what is in it; and a command is one still.
    const auto all = all_of(file);
    for (const std::string_view word : {"Dear", "Ada", "sch", "letter to", "secret", "nobody"}) expect(!all.contains(word)) << word;
    std::size_t commands = 0, letters = 0;
    for (const auto& each : session->said()) {
        if (const auto* key = std::get_if<Key>(&each.message)) commands += key->press == Press::down && key->symbol == 's' && key->modifiers == opensal::mod::ctrl;
        if (const auto* text = std::get_if<Text>(&each.message)) letters += text->text.size();
        if (const auto* files = std::get_if<Files>(&each.message)) expect(files->names.size() == 1 && files->names[0].ends_with("xxxxxxxxxxx.txt") && each.files == std::vector<std::uint64_t>{22}) << "its name and its length";
    }
    expect(commands == 1u && letters == 15u) << commands << letters;
    std::filesystem::remove(file);
}};
static UTest Record__AProgramThatDoesOtherwiseIsFound{"Record.AProgramThatDoesOtherwiseIsFound", tag{"record"}, clause{"SAL-RECORD"}, [] {
    const auto file = in("session");
    const auto seen = a_person(file);
    const auto session = osal::Session::read(file);
    expect(fatal(session.has_value()));
    expect(again(*session, 0xff405060).second != seen) << "one that draws something else";
    // One that asks for what this one does not: the session goes no further than what was asked for.
    auto other = session->said();
    const auto opened = std::ranges::find_if(other, [](const osal::Said& s) { return std::holds_alternative<Open>(s.message); });
    other.insert(std::next(opened), osal::Said{.when = opened->when, .side = osal::Side::program, .files = {}, .message = Pop{.surface = 2, .of = 1, .width = 9, .height = 9}});
    const auto [said, picture] = again(osal::Session{std::move(other)}, 0xff203040, 300ms);
    expect(!said.has_value() && said.error().contains("asked 2 times")) << (said ? "it went on" : said.error());
    // One that is gone before the person is; and one that ends after all they did, which is as it was.
    auto early = session->said(), late = session->said();
    early.push_back({.when = early.back().when + 300'000'000, .side = osal::Side::provider, .files = {}, .message = Text{.surface = 1, .typed = true, .text = "x"}});
    late.push_back({.when = late.back().when + 300'000'000, .side = osal::Side::provider, .files = {}, .message = State{.surface = 1, .size = 9, .width = 9, .height = 9}});
    late.push_back({.when = late.back().when + 1'000'000, .side = osal::Side::provider, .files = {}, .message = Pointer{.surface = 1, .does = Does::comes}});
    const auto gone = again(osal::Session{std::move(early)}).first;
    expect(!gone.has_value() && gone.error().contains("was gone")) << (gone ? "it went on" : gone.error());
    expect(again(osal::Session{std::move(late)}).first.has_value());
    // What is no session is none.
    std::ofstream{file, std::ios::binary} << "something else";
    expect(!osal::Session::read(file).has_value());
    std::filesystem::remove(file);
}};
static UTest Record__NobodyIsNamed{"Record.NobodyIsNamed", tag{"record"}, clause{"SAL-RECORD"}, [] {
    const auto of = [](auto message) { return std::get<decltype(message)>(osal::without_words(message)); };
    expect(of(Reader{.who = "person:ada"}).who == "xxxxxxxxxx");
    expect(of(Title{.title = "To Ada"}).title == "xxxxxx");
    expect(of(openhal::provider::Gone{.reason = "no /home/ada"}).reason == "xxxxxxxxxxxx");
    expect(of(openhal::provider::There{.device = {.id = "7", .name = "Ada's Controller"}}).device.name.empty());
    // What kind a file is stays, and nothing else that follows a dot.
    expect(of(Files{.names = {"Ada.txt", "Ada.for Ada", "Ada.letters", "Ada.", ".ada", "Ada.Übung", "a.tar.gz"}}).names
           == std::vector<std::string>{"xxx.txt", "xxxxxxxxxxx", "xxxxxxxxxxx", "xxxx", "xxxx", "xxxxxxxxx", "xxxxx.gz"});
    // What names a part or a kind of data is no person's.
    expect(of(Offer{.types = {"text/plain"}}).types == std::vector<std::string>{"text/plain"});
}};
static UTest Record__WhatIsWrittenLaterIsLater{"Record.WhatIsWrittenLaterIsLater", tag{"record"}, clause{"SAL-RECORD"}, [] {
    const auto file = in("both");
    auto       ends = link::End::pair(), shows = link::End::pair();
    auto       recorder = osal::Recorder::between(std::move(ends->second), std::move(shows->first), file);
    expect(fatal(recorder.has_value()));
    constexpr int kEach = 5000;
    const auto    says = [](std::shared_ptr<link::End> end, auto message) { return std::jthread{[=] { for (int i = 0; i < kEach; ++i) end->send(encode(message)); }}; };
    const auto    hears = [](std::shared_ptr<link::End> end) { return std::jthread{[=] { for (int i = 0; i < kEach && end->receive(); ++i) {} }}; };
    {
        const auto a = says(ends->first, Title{.surface = 1, .title = "a"}), b = says(shows->second, Shown{1, 1, 1}), c = hears(ends->first), d = hears(shows->second);
    }
    ends->first.reset(), shows->second.reset();    // who is told so on every system
    (*recorder)->wait(), recorder->reset();
    const auto session = osal::Session::read(file);
    expect(fatal(session.has_value())) << (session ? "" : session.error());
    expect(session->said().size() == 2u * kEach);
    expect(std::ranges::is_sorted(session->said(), {}, &osal::Said::when));
    // Said by the file itself, not put right as it is read.
    const auto all = all_of(file);
    const auto        number = [&](std::size_t at, int of) { std::uint64_t v = 0; for (int i = 0; i < of; ++i) v |= std::uint64_t{static_cast<unsigned char>(all[at + static_cast<std::size_t>(i)])} << (8 * i); return v; };
    std::uint64_t     last = 0;
    bool              later = true;
    for (std::size_t at = all.find('\n') + 1; at + 14 <= all.size(); at += 14 + number(at + 13, 1) * 8 + number(at, 4)) later = later && number(at + 4, 8) >= last, last = number(at + 4, 8);
    expect(later && last > 0 && last < 60'000'000'000ull);
    std::filesystem::remove(file);

    auto pair = link::End::pair();
    for (const double pace : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()}) expect(!osal::say_again(pair->second, *session, {.pace = pace}).has_value());
}};
