// A program used by its windows: what is seen of it, and what is done to it.
import std;
import mcpplibs.mtest;
import opensal.keys;
import osal.client;
import osal.client.chosen;
import osal.desk;

using namespace mcpplibs::mtest;
using namespace osal;
using namespace opensal::surface;

namespace {
template <class M> std::optional<M> until(Desk& desk, auto is_so) {
    while (auto m = desk.receive())
        if (auto* of = std::get_if<M>(&*m); of && is_so(*of)) return std::move(*of);
    return std::nullopt;
}
void window(Desk& desk) {
    desk.send(Open{.surface = 1, .title = "one", .width = 64, .height = 48});
    expect(fatal(until<State>(desk, [](const State& s) { return (s.flags & opensal::is::typed_to) != 0; }).has_value()));
}
std::uint32_t word(std::span<const std::byte> b, std::size_t at) {
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i) v = v << 8 | std::to_integer<std::uint32_t>(b[at + i]);
    return v;
}
}  // namespace

UTest Headless__TextIsWrittenOrTyped{"Headless.TextIsWrittenOrTyped", tag{"headless"}, clause{"SAL-HEADLESS"}, [] {
    Desk desk;
    window(desk);
    // To a program that wants no text, by keys: those the keyboard has.
    expect(desk.person().writes(1, "Hi!"));
    std::string typed;
    while (typed.size() < 3) {
        const auto key = until<Key>(desk, [](const Key& k) { return k.press == Press::down && k.symbol < 0x100; });
        expect(fatal(key.has_value()));
        typed.push_back(static_cast<char>(key->symbol));
    }
    expect(typed == "Hi!") << typed;
    expect(!desk.person().writes(1, "你好") && !desk.person().writes(9, "a") && !desk.person().writes(1, "\xff"));
    // To one that does, as an input method has it.
    desk.send(Typing{.surface = 1, .wanted = true});
    for (int i = 0; i < 1000 && !desk.person().displays().wants_text(display_of(1)); ++i) std::this_thread::sleep_for(std::chrono::milliseconds{5});
    std::string text = "第一行 ";
    for (int i = 0; i < 2000; ++i) text += "字";
    expect(desk.person().writes(1, text + "\nsecond"));
    std::string written;
    bool enter = false;
    while (!written.ends_with("second")) {
        auto m = desk.receive();
        expect(fatal(m.has_value()));
        if (const auto* t = std::get_if<Text>(&*m)) written += t->text;
        if (const auto* k = std::get_if<Key>(&*m); k && k->press == Press::down && k->symbol == opensal::keys::sym::enter) enter = written.size() == text.size();
    }
    expect(written == text + "second" && enter);
    expect(desk.person().strikes(1, "Ctrl+Shift+S") && !desk.person().strikes(1, "Ctrl+Nothing"));
    const auto saved = until<Key>(desk, [](const Key& k) { return k.symbol == 'S'; });
    expect((saved && (saved->modifiers & 3) == 3));
}};

// A person who cannot see has their system read to them: what reads there is brought to the program.
UTest Headless__ASystemReadsAProgramToAPerson{"Headless.ASystemReadsAProgramToAPerson", tag{"headless"}, clause{"SAL-SUBJECT"}, [] {
    const std::string protocol = "openmui.tree@0.1";
    Desk              desk;
    auto&             system = desk.person().displays();
    window(desk);
    const auto said = [&](std::uint32_t surface) { return system.speaks(display_of(surface)); };
    const auto sooner = [](auto is_so) {
        for (int i = 0; i < 1000 && !is_so(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds{5});
        return is_so();
    };
    system.reads(true);
    desk.send(Speaks{.protocol = protocol, .surface = 1, .node = "main"});
    expect(sooner([&] { return said(1).has_value(); }) && said(1)->protocol == protocol && said(1)->node == "main");
    const auto reader = until<Reader>(desk, [](const Reader&) { return true; });
    auto       held = desk.takes();
    expect(fatal(reader && held.size() == 1 && reader->protocol == protocol && reader->who == "person" && reader->most <= May::external));
    // The connection is theirs and the program's: nobody is between.
    link::End program{held.front().release().h};
    const auto theirs = system.reading(protocol);
    expect(fatal(theirs != nullptr));
    const auto words = [](std::string_view text) { return std::vector<std::byte>(std::as_bytes(std::span(text)).begin(), std::as_bytes(std::span(text)).end()); };
    const auto passes = [&](link::End& from, link::End& to, std::string_view text) {
        if (!from.send(words(text))) return false;
        const auto received = to.receive();
        return received && received->bytes == words(text);
    };
    expect(passes(*theirs, program, "what is there?") && passes(program, *theirs, "a button"));
    // Another window of it, and then no more of the first.
    desk.send(Open{.surface = 2, .title = "two", .width = 64, .height = 48});
    desk.send(Speaks{.protocol = protocol, .surface = 2, .node = "other"});
    expect(sooner([&] { return said(2).has_value(); }) && said(2)->node == "other");
    // It speaks otherwise from now on: both are told of so, and a reader of the new kind is brought.
    desk.send(Speaks{.protocol = "another.tree@2", .surface = 2, .node = "other"});
    expect(sooner([&] { return said(1) && said(1)->protocol == "another.tree@2" && said(2) && said(2)->protocol == "another.tree@2"; }) && said(1)->node == "main");
    desk.send(Speaks{.protocol = "", .surface = 0});
    expect(sooner([&] { return !said(1).has_value() && !said(2).has_value(); })) << "a program that means nothing any more is not read";
}};

UTest Headless__WhatAPersonChoseIsUsedByItsHandle{"Headless.WhatAPersonChoseIsUsedByItsHandle", tag{"headless"}, clause{"SAL-PICK"}, [] {
    // Gone when the case ends, after all that holds a file of it: Windows removes no file that is open.
    struct Place {
        std::filesystem::path at = std::filesystem::temp_directory_path() / std::format("osal-chosen-{}", std::chrono::steady_clock::now().time_since_epoch().count());
        ~Place() {
            std::error_code left;
            std::filesystem::remove_all(at, left);
        }
    } const place;
    const auto& at = place.at;
    std::filesystem::create_directories(at / "within");
    Desk desk;
    window(desk);
    std::ofstream{at / "b.txt"} << "what it holds, and more";
    std::ofstream{at / "a.txt"} << "";
    const auto chosen = [&](What what, std::filesystem::path path) -> std::optional<client::Chosen> {
        desk.person().displays().chooses([path](const display::Pick&) { return std::vector{path}; });
        desk.points(1, 5, 5), desk.presses(1, opensal::button::left, true), desk.presses(1, opensal::button::left, false);
        const auto pressed = until<Pointer>(desk, [](const Pointer& p) { return p.does == Does::presses; });
        static std::uint64_t number = kPicked;
        desk.send(Pick{.number = ++number, .surface = 1, .act = pressed ? pressed->act : 0, .what = what});
        const auto files = until<Files>(desk, [](const Files&) { return true; });
        auto       held = desk.takes();
        if (!files || files->names.size() != 1 || held.size() != 1) return std::nullopt;
        return client::Chosen{files->names.front(), std::move(held.front())};
    };
    const auto all = chosen(What::directory, at);
    expect(fatal(all && all->directory() && !all->read()));
    const auto within = all->entries();
    expect(fatal(within && within->size() == 3)) << (within ? std::to_string(within->size()) : within.error());
    expect((*within)[0].name == "a.txt" && !(*within)[0].directory && (*within)[1].name == "b.txt" && (*within)[2].name == "within" && (*within)[2].directory);
    const auto held = all->open("b.txt");
    expect(fatal(held.has_value()));
    expect(held->read() == "what it holds, and more" && !held->read(4)) << "no more than is asked for";
    expect(all->open("a.txt").value().read() == "" && all->open("within").value().directory() && !all->open("nothing") && !held->open("b.txt"));
    expect(!held->write("changed")) << "a directory is only to be read";

    const auto saved = chosen(What::save, at / "b.txt");
    expect(fatal(saved && !saved->directory()));
    expect(saved->write("short") && !saved->entries());
    std::ifstream file{at / "b.txt"};
    expect(std::string{std::istreambuf_iterator<char>{file}, {}} == "short");
}};

UTest Headless__ADirectoryIsToldWhole{"Headless.ADirectoryIsToldWhole", tag{"headless"}, clause{"SAL-PICK"}, timeout{std::chrono::seconds{60}}, [] {
    struct Place {
        std::filesystem::path at = std::filesystem::temp_directory_path() / std::format("osal-many-{}", std::chrono::steady_clock::now().time_since_epoch().count());
        ~Place() {
            std::error_code left;
            std::filesystem::remove_all(at, left);
        }
    } const place;
    std::filesystem::create_directories(place.at);
    // More than a program may have open at once; and a pipe, which opens only for who writes into it.
    for (int i = 0; i < 1500; ++i) std::ofstream{place.at / std::format("f{:05}", i)} << i;
    // (Asked for only where a system has such a thing: a tool of the same name on Windows leaves a file.)
    constexpr bool pipes = std::filesystem::path::preferred_separator == '/';
    const bool piped = pipes && std::system(std::format("mkfifo \"{}\"", (place.at / "pipe").string()).c_str()) == 0;
    std::error_code no_link;
    std::filesystem::create_symlink("f00007", place.at / "link", no_link);
    Desk desk;
    window(desk);
    desk.person().displays().chooses([at = place.at](const display::Pick&) { return std::vector{at}; });
    desk.points(1, 5, 5), desk.presses(1, opensal::button::left, true), desk.presses(1, opensal::button::left, false);
    const auto pressed = until<Pointer>(desk, [](const Pointer& p) { return p.does == Does::presses; });
    desk.send(Pick{.number = kPicked + 1, .surface = 1, .act = pressed ? pressed->act : 0, .what = What::directory});
    const auto files = until<Files>(desk, [](const Files&) { return true; });
    auto       held = desk.takes();
    expect(fatal(files && files->names.size() == 1 && held.size() == 1));
    const client::Chosen all{files->names.front(), std::move(held.front())};
    const auto within = all.entries();
    expect(fatal(within.has_value()));
    expect(within->size() == 1500u + !no_link) << within->size() << (piped ? " with a pipe beside them" : "");
    expect(!std::ranges::contains(*within, "pipe", &client::Chosen::Entry::name) && !all.open("pipe"));
    expect(all.open("f01499").value().read() == "1499");
    if (!no_link) expect(all.open("link").value().read() == "7") << "a link is what it leads to";
}};

UTest Headless__APictureIsAFileOthersRead{"Headless.APictureIsAFileOthersRead", tag{"headless"}, clause{"SAL-HEADLESS"}, [] {
    openhal::display::Seen seen{300, 200, std::vector<std::uint32_t>(300 * 200, 0xff204060u), 1};
    std::mt19937 random{7};
    for (std::size_t i = 0; i < 9000; ++i) seen.pixels[i] = 0xff000000u | (random() & 0xffffff);
    const auto file = png(seen);
    expect(word(file, 0) == 0x89504e47u && word(file, 8) == 13u && word(file, 16) == 300u && word(file, 20) == 200u);
    expect(file.size() < 9000 * 4) << "what repeats costs little: " << file.size();
    // Another reader of the format judges it, where there is one (tools/ci); here, that its parts are whole.
    std::size_t at = 8, parts = 0;
    while (at < file.size()) at += 12 + word(file, at), ++parts;
    expect(at == file.size() && parts == 3u);
    if (const char* out = std::getenv("OSAL_TEST_PNG")) {
        std::ofstream to{out, std::ios::binary};
        to.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
    }
}};

// One picture of another size between two of this one: the next is drawn whole, and nothing beyond itself.
UTest Headless__WhatIsDrawnAgainIsOfTheSizeThereIs{"Headless.WhatIsDrawnAgainIsOfTheSizeThereIs", tag{"headless"}, clause{"SAL-HEADLESS"}, [] {
    Headless person;
    auto     ends = openhal::link::End::pair();
    expect(fatal(ends.has_value()));
    std::jthread serves{[&, end = ends->second] { serve(end, person.stage()); }};
    ends->second.reset();
    auto met = client::Surfaces::at({std::move(ends->first), nullptr});
    expect(fatal(met.has_value()));
    const auto     program = *std::move(met);
    client::Window one{program, Open{.title = "one", .width = 200, .height = 100}};
    const auto     draws = [&](std::uint32_t width, std::uint32_t height) {
        for (;;) {
            if (one.state().wide == width && one.state().high == height)
                if (const auto canvas = one.next()) return one.show({{0, 0, 10, 10}}), canvas->stale;
            const auto message = program->wait(std::chrono::seconds{10});
            expect(fatal(message.has_value()));
            one.hear(*message);
        }
    };
    draws(200, 100), draws(200, 100);
    expect(draws(200, 100) == std::vector<opensal::Rect>{{0, 0, 10, 10}});
    person.resizes(one.number(), 300, 60);
    expect(draws(300, 60) == std::vector<opensal::Rect>{{0, 0, 300, 60}});
    person.resizes(one.number(), 200, 100);
    expect(draws(200, 100) == std::vector<opensal::Rect>{{0, 0, 200, 100}});
}};

// From the keyboard of the displays to the program, by osal: two connections, and a thread at each end of both.
UTest Headless__AKeyIsThereAtOnce{"Headless.AKeyIsThereAtOnce", tag{"headless"}, clause{"SAL-INPUT"}, [] {
    using Clock = std::chrono::steady_clock;
    Desk desk;
    window(desk);
    std::vector<std::chrono::nanoseconds> took;
    for (int i = 0; i < 500; ++i) {
        const auto began = Clock::now();
        expect(fatal(desk.types(1, 30, i % 2 == 0)));
        expect(fatal(until<Key>(desk, [](const Key&) { return true; }).has_value()));
        took.push_back(Clock::now() - began);
        std::this_thread::sleep_for(std::chrono::microseconds{200});    // as from a hand: each of them finds everybody asleep
    }
    std::ranges::sort(took);
    const auto us = [&](std::size_t n) { return std::chrono::duration<double, std::micro>(took[n]).count(); };
    std::println("a key reaches the program after {:.0f} us, 99 of 100 within {:.0f} us", us(took.size() / 2), us(took.size() * 99 / 100));
    // A moment nobody notices, on a computer however busy: what it is on one that is not is in docs/architecture.md.
    expect(lt(took[took.size() / 2], std::chrono::nanoseconds{std::chrono::milliseconds{10}}));
}};

// Several programs may have their windows in one: what one of them does to its own memory ends it alone.
UTest Headless__AMemoryMadeShorterEndsItsProgramAlone{"Headless.AMemoryMadeShorterEndsItsProgramAlone", tag{"headless"}, clause{"SAL-HEADLESS"}, [] {
    Desk one, other;
    std::map<Desk*, State> state;
    for (auto* desk : {&one, &other}) {
        desk->send(Open{.surface = 1, .title = "one", .width = 64, .height = 48});
        const auto told = until<State>(*desk, [](const State& s) { return s.size != 0; });
        expect(fatal(told.has_value()));
        state[desk] = *told;
        const auto unit = link::Shared::unit(), needs = std::uint64_t{told->wide} * told->high * 4;
        const auto bytes = desk->memory((needs + unit - 1) / unit * unit);
        desk->send(openhal::provider::Memory{1, bytes.size()});
        desk->send(Frame{.surface = 1, .number = 1, .size = told->size, .memory = 1, .stride = told->wide * 4, .width = told->wide, .height = told->high});
        expect(fatal(until<Shown>(*desk, [](const Shown& s) { return s.number == 1; }).has_value()));
    }
    const auto again = [&](Desk& desk) {
        const auto& s = state[&desk];
        desk.send(Frame{.surface = 1, .number = 2, .size = s.size, .memory = 1, .stride = s.wide * 4, .width = s.wide, .height = s.high});
    };
    const auto shown = [](Desk& desk) { return until<Shown>(desk, [](const Shown& s) { return s.number == 2; }).has_value(); };
    const bool shorter = one.shortens();    // a system may keep the length of a memory, and of one that is mapped
    again(one);
    expect(shorter ? one.ended() == Ended::no_displays : shown(one));
    again(other);
    expect(shown(other));
}};
