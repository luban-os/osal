// The program `letter` as somebody uses it who has only its windows: writing, copying, pasting, a menu, a second window, a file
// that is dropped, and closing.
import std;
import mcpplibs.mtest;
import mcpplibs.os.process;
import openkal.conn;
import openkal.fs;
import openkal.types;
import openhal.display.headless;
import osal.headless;
import osal.screen;
import osal.server;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;
namespace os = mcpplibs::os;

namespace {

bool sooner(auto is_so) {
    for (int i = 0; i < 1000; ++i) {
        if (is_so()) return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}

// A name at which a program is given its windows, once.
struct Name {
    std::filesystem::path at;
    kal_listener          listener {};
    explicit Name(int n) : at{std::filesystem::temp_directory_path() / std::format("osal-letter-{}-{}", std::chrono::steady_clock::now().time_since_epoch().count() % 100'000'000, n)} {
        std::filesystem::create_directories(at);
        kal_dir    directory{};
        const auto path = at.string();
        kal_uintptr used = 0;
        kal_dir     root{};
        std::string_view rest = path;
        // The volume the name is on, and what follows it.
        for (kal_uintptr i = 0; i < kal_fs_preopen_count(); ++i) {
            std::array<char, 512> name{};
            kal_dir d{};
            if (kal_fs_preopen(i, &d, name.data(), name.size(), &used) != kal_ok) continue;
            const std::string_view is{name.data(), used};
            if (!path.starts_with(is) || (root.h && is.size() <= path.size() - rest.size())) continue;
            root = d, rest = std::string_view{path}.substr(is.size());
        }
        while (rest.starts_with('/') || rest.starts_with('\\')) rest.remove_prefix(1);
        expect(fatal(kal_fs_open_dir(root, rest.data(), rest.size(), &directory) == kal_ok)) << path;
        const kal_place place{sizeof(kal_place), directory, "s", 1, nullptr};
        expect(fatal(kal_conn_listen(kal::conn::messages_with_handles.bits, &place, &listener) == kal_ok));
        kal_close(kal_handle{kal::kind::dir, directory.h});
    }
    ~Name() {
        kal_close(kal_handle{kal::kind::listener, listener.h});
        std::error_code ignored;
        std::filesystem::remove_all(at, ignored);
    }
};

}  // namespace

// `letter`, started with its windows at that name.
os::process::process started(const Name& name) {
    const auto* program = std::getenv("MCPP_BIN_LETTER");
    if (!program) skip("the program is given by `mcpp test`");
    os::process::spawn_options options;
    options.program = program;
    options.env.emplace_back("OPENSAL", "local:" + (name.at / "s").string());
    auto letter = os::process::process::spawn(options);
    expect(fatal(letter.has_value())) << (letter ? "" : letter.error().message());
    return std::move(*letter);
}
std::jthread serves(const Name& name, osal::Raise raise) {
    return std::jthread{[&name, raise = std::move(raise)] {
        kal_conn c{};
        if (kal_conn_accept(name.listener, &c) == kal_ok) osal::serve(std::make_shared<osal::link::End>(c.h), raise);
    }};
}

UTest Letter__IsUsedByItsWindows{"Letter.IsUsedByItsWindows", tag{"letter"}, clause{"SAL-PROGRAM"}, timeout{std::chrono::minutes{2}}, [] {
    Name name{1};
    osal::Headless person;
    const auto windows = serves(name, person.stage());
    auto letter = started(name);

    const auto drawn = [&](std::size_t n) { return person.windows().size() == n && std::ranges::all_of(person.windows(), [](const auto& w) { return w.frames > 0; }); };
    expect(fatal(sooner([&] { return drawn(1); }))) << "its window is seen";
    const auto first = person.windows().front();
    expect(first.title == "A letter" && first.width == 480u);
    const auto blank = person.sees(first.surface)->pixels;

    expect(fatal(sooner([&] { return person.displays().wants_text(osal::display_of(first.surface)); })));
    expect(person.writes(first.surface, "hello 世界"));
    expect(sooner([&] { return person.sees(first.surface)->pixels != blank; })) << "what is written is seen";
    // What it holds is learned as any person learns it: it is copied.
    const auto holds = [&](std::string_view what) {
        return sooner([&] {
            person.strikes(first.surface, "Ctrl+C");
            const auto copied = person.pastes();
            return copied && copied->contains(what);
        });
    };
    expect(holds("dear reader,\nhello 世界"));
    person.copies(", and more");
    person.strikes(first.surface, "Ctrl+V");
    expect(holds("hello 世界, and more"));

    // The other button opens a menu, whose first line is another window.
    person.clicks(first.surface, 200, 100, opensal::button::right);
    expect(fatal(sooner([&] { return drawn(2); }))) << "a menu";
    const auto menu = person.windows().back();
    expect(menu.width == 150u && menu.height == 56u);
    person.clicks(menu.surface, 20, 12);
    expect(fatal(sooner([&] { return drawn(2) && person.windows().back().title == "A letter, 2"; }))) << "another window, and no menu";

    const auto file = name.at / "a file.txt";
    std::ofstream{file} << "what it says";
    person.drops(first.surface, 50, 50, {file});
    expect(holds("a file.txt"));

    for (const auto& w : person.windows()) person.closes(w.surface);
    const auto ended = letter.wait_for(10s);
    expect((ended && *ended && (*ended)->code == 0)) << "it ends when its windows are closed";
}};

// The same program, with nothing said to it of where it is: windows that nobody sees, and a machine's one monitor.
UTest Letter__LooksTheSameWhereverItIs{"Letter.LooksTheSameWhereverItIs", tag{"letter"}, clause{"SAL-PROGRAM"}, clause{"SAL-SCREEN"}, timeout{std::chrono::minutes{2}}, [] {
    namespace ev = openhal::input::ev;
    std::vector<std::uint32_t> pictures[2];
    {
        Name name{2};
        osal::Headless person;
        const auto windows = serves(name, person.stage());
        auto letter = started(name);
        expect(fatal(sooner([&] { return !person.windows().empty() && person.windows().front().frames > 0; })));
        const auto w = person.windows().front().surface;
        const auto blank = person.sees(w)->pixels;
        expect(fatal(sooner([&] { return person.displays().wants_text(osal::display_of(w)); })));
        person.writes(w, "abc");
        expect(sooner([&] { return (pictures[0] = person.sees(w)->pixels) != blank; }));
        person.closes(w);
        expect(letter.wait_for(10s).has_value());
    }
    {
        Name name{3};
        openhal::display::Headless monitor{{.displays = {{.name = "a monitor", .modes = {{480, 320, 60000}}}}}};
        auto ends = osal::link::End::pair();
        expect(fatal(ends.has_value()));
        std::jthread provides{[&, end = std::move(ends->second)]() mutable { openhal::display::serve(std::move(end), monitor); }};
        const auto windows = serves(name, osal::as_it_can(osal::provided_by({std::move(ends->first), nullptr})));
        auto letter = started(name);
        // Keys write there, where no input method does.
        expect(sooner([&] {
            if (!pictures[1].empty() && pictures[1] == pictures[0]) return true;
            const auto seen = monitor.sees(3);
            if (!seen || seen->frames < 1) return false;
            if (pictures[1].empty()) {
                std::this_thread::sleep_for(300ms);
                for (const std::uint16_t code : {30, 48, 46}) monitor.types(3, {{ev::key, code, 1}}), monitor.types(3, {{ev::key, code, 0}});
            }
            pictures[1] = monitor.sees(3)->pixels;
            return false;
        })) << "the pictures are the same";
        letter.kill();
    }
}};
