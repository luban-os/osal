// osal.far.relay: the windows here of a program that runs on another device. To whoever shows windows on this one it is a program as any, with
// shared memory and handles; the program itself is at the other end of a stream (opensal §10), which may break and be another's afterwards.
// What comes by it is as little believed as what a program says.
export module osal.far.relay;

import std;
export import osal.far.line;
export import osal.client;

export namespace osal::far {

namespace link = openhal::link;

class Relay {
public:
    struct Options {
        // How long the windows stay where the stream has broken, and what is told of that: not of one another took the place of.
        std::chrono::nanoseconds               keeps { std::chrono::minutes{5} };
        std::function<void()>                  broken;
    };
    // Upon the surfaces of this device.
    static std::expected<std::unique_ptr<Relay>, std::string> upon(link::Provider surfaces, Options options);
    static std::expected<std::unique_ptr<Relay>, std::string> upon(link::Provider surfaces) { return upon(std::move(surfaces), Options{}); }
    ~Relay();
    // The program is at the other end of this stream from now on. From any thread.
    void take(std::shared_ptr<Way> way);
    // From any thread as well: the windows go, and the program is told.
    void end();

    enum class Ended : std::uint8_t { program, wrong, person, surfaces, unreachable, asked };
    // Until one of the two is gone for good; `wrong`: the program said what does not fit.
    Ended run();
    // Why, in words, once it has ended.
    const std::string& why() const;

private:
    struct State;
    explicit Relay(std::unique_ptr<State> state);
    std::unique_ptr<State> s_;
};

}  // namespace osal::far

module :private;

import openhal.far.picture;
import openhal.link.talk;
import openkal.fs;
import openkal.types;

namespace osal::far {
namespace {

using openhal::far::Picture, openhal::far::Rect, openhal::far::take_pixels;
using openhal::link::Misfit, openhal::link::now;
using openhal::provider::Gone;
using osal::client::Surfaces, osal::client::Window, osal::client::Memory;
namespace provider = openhal::provider;
namespace surface = opensal::surface;
namespace is = opensal::is;
namespace part = opensal::part;

constexpr std::uint64_t kAgain = 10'000'000'000;    // within which what was there is opened again
constexpr std::size_t   kMostRects = 200;
constexpr std::uint32_t kGround = 0xff6b6b6b;       // where a picture that is not anybody's any more does not reach

struct One {
    std::unique_ptr<Window>              window;
    bool                                 popup { false }, again { true };
    Picture                              picture;               // as the program last said it
    std::uint32_t                        size { 0 };            // the number of the size it is of
    std::vector<surface::Shifted>        shifts;                // said, and of the frame that comes
    std::vector<Rect>                    changed;               // since what was shown last
    std::uint64_t                        newest { 0 }, shows { 0 };    // the program's numbers: the last frame, and the one that is shown now
    bool                                 fresh { false }, grey { false };    // there is something to be shown; nobody is behind it
    std::shared_ptr<Memory>              icon, cursor;
};

// What a file holds, if it is one and no larger than a stream carries.
std::optional<std::vector<std::byte>> read(const link::Held& held) {
    kal_node_info info{};
    info.self_size = sizeof info;
    if (!held.file() || kal_fs_file_info(kal_file{held.file()}, kal::fs::field::size, &info) != kal_ok || info.size > kMostContent) return std::nullopt;
    std::vector<std::byte> out(static_cast<std::size_t>(info.size));
    for (std::size_t at = 0; at < out.size();) {
        const auto n = kal_fs_read_at(kal_file{held.file()}, out.data() + at, out.size() - at, at);
        if (n <= 0) return std::nullopt;
        at += static_cast<std::size_t>(n);
    }
    return out;
}

}  // namespace

struct Relay::State {
    // Before all that rings from a thread of its own, and so there until those threads are gone.
    std::mutex                         mutex;
    std::condition_variable            changed;
    bool                               rung { false }, asked { false };
    std::shared_ptr<Surfaces>          surfaces;
    Options                            options;
    std::shared_ptr<Way>               next;                    // one that takes the place of the stream
    std::unique_ptr<Line>              line;
    std::map<std::uint32_t, One>       all;
    std::optional<std::uint64_t>       until, again;            // when it is given up; when what was not opened again goes
    std::vector<surface::File>         files;                   // of an answer that comes in several messages
    std::vector<std::vector<std::byte>> contents;
    std::optional<Ended>               over;
    std::string                        why;

    void ring() {
        {
            const std::lock_guard held{mutex};
            rung = true;
        }
        changed.notify_all();
    }
    void rest() {
        std::optional<std::uint64_t> due = until;
        if (again) due = std::min(due.value_or(*again), *again);
        std::unique_lock held{mutex};
        if (!due) changed.wait(held, [&] { return rung; });
        else if (const auto at = now(); at < *due) changed.wait_for(held, std::chrono::nanoseconds{*due - at}, [&] { return rung; });
        rung = false;
    }
    void ends(Ended how, std::string reason) {
        if (!over) over = how, why = std::move(reason);
    }
    void say(surface::Message message) { say(Carried{std::move(message), {}}); }
    void say(Carried carried) {
        if (line) line->say(std::move(carried));
    }
    One* at(std::uint32_t number) {
        const auto found = all.find(number);
        return found == all.end() ? nullptr : &found->second;
    }

    // ── the stream ──────────────────────────────────────────────────

    void meets(std::shared_ptr<Way> way) {
        if (line) breaks();
        line = std::make_unique<Line>(std::move(way), [this] { ring(); });
        auto hello = surfaces->hello();
        hello.interfaces = {std::string(opensal::kInterface)};
        std::erase_if(hello.parts, [](const std::string& p) { return p == part::subject || p == part::drag || p == part::save || p == part::far; });
        hello.parts.emplace_back(part::far);
        say(std::move(hello));
        for (auto& [n, one] : all) one.again = false;
        until.reset();
        again = all.empty() ? std::nullopt : std::optional(now() + kAgain);
    }
    // Nobody is behind the windows. They stay for a while, and it is seen that they do nothing.
    void breaks() {
        line.reset();
        again.reset(), files.clear(), contents.clear();
        std::vector<std::uint32_t> popups;
        for (auto& [n, one] : all)
            if (one.popup) popups.push_back(n);
        for (const auto n : popups) all.erase(n);
        for (auto& [n, one] : all) {
            one.grey = one.fresh = true, one.shifts.clear(), one.changed.clear();
            surfaces->say(surface::Hold{n, false, false, 0});
            surfaces->say(surface::Typing{.surface = n});
            surfaces->say(surface::Cursor{.surface = n, .name = "wait"});
            shows(n, one);
        }
        until = now() + static_cast<std::uint64_t>(options.keeps.count());
    }

    // ── what the program says ───────────────────────────────────────

    void hear(const Carried& c) {
        std::visit([&](const auto& m) { take(m, c.content); }, c.message);
    }
    using Content = std::span<const std::byte>;

    void take(const provider::Ended& e, Content) { ends(Ended::program, e.reason); }
    void take(const surface::Open& o, Content) {
        if (auto* const one = at(o.surface); one && !one->again && !one->popup) return comes_back(*one, o.title);
        comes(o.surface, std::make_unique<Window>(surfaces, o), false);
    }
    void take(const surface::Pop& p, Content) { comes(p.surface, std::make_unique<Window>(surfaces, p), true); }
    void comes(std::uint32_t number, std::unique_ptr<Window> window, bool popup) {
        if (all.contains(number)) throw Misfit{std::format("a surface cannot have the number {}", number)};
        if (all.size() >= opensal::kMostSurfaces) return say(Gone{number, std::format("a program has at most {} surfaces", opensal::kMostSurfaces)});
        all[number] = One{.window = std::move(window), .popup = popup};
    }
    // It is the one that was there, as it stands.
    void comes_back(One& one, const std::string& title) {
        one.again = true;
        surfaces->say(surface::Title{one.window->number(), title});
        surfaces->say(surface::Cursor{.surface = one.window->number(), .name = "default"});
        if (one.window->state().size) say(one.window->state());
    }
    void take(const surface::Shut& s, Content) { all.erase(s.surface); }    // and what is of it is said to be gone

    void take(const surface::Shifted& s, Content) {
        auto* const one = at(s.surface);
        if (!one) return;
        if (one->shifts.size() >= 16) throw Misfit{"more moved than a frame tells of"};
        one->shifts.push_back(s);
    }
    void take(const surface::Frame& f, Content content) {
        auto* const one = at(f.surface);
        if (!one) return;
        const auto shifts = std::exchange(one->shifts, {});
        const auto& state = one->window->state();
        // Of a size it no longer has: the first of the next one is whole.
        if (f.size != state.size) return say(surface::Shown{f.surface, f.number, 0});
        if (f.width != state.wide || f.height != state.high || f.width > 16384 || f.height > 16384) throw Misfit{"a frame is not as large as its surface"};
        const Rect all_of{0, 0, static_cast<std::int32_t>(f.width), static_cast<std::int32_t>(f.height)};
        const bool whole = f.changed.empty();
        if (one->size != f.size || one->picture.width != f.width || one->picture.height != f.height) {
            if (!whole) throw Misfit{"the first frame of a size is not whole"};
            one->picture.sized(f.width, f.height), one->size = f.size, one->changed.clear();
        }
        auto& p = one->picture;
        if (!whole)
            for (const auto& s : shifts) {
                const auto within = [&](std::uint32_t x, std::uint32_t y) { return std::uint64_t{x} + s.width <= f.width && std::uint64_t{y} + s.height <= f.height; };
                if (!within(s.left, s.top) || !within(s.x, s.y)) throw Misfit{"what moved does not lie within the picture"};
                const auto i = [](std::uint32_t v) { return static_cast<std::int32_t>(v); };
                shift(p, {{i(s.left), i(s.top), i(s.width), i(s.height)}, i(s.x), i(s.y)});
                one->changed.push_back({i(s.x), i(s.y), i(s.width), i(s.height)});
            }
        std::vector<Rect> changed;
        for (std::size_t n = 0; n + 4 <= f.changed.size(); n += 4)
            changed.push_back({static_cast<std::int32_t>(f.changed[n]), static_cast<std::int32_t>(f.changed[n + 1]), static_cast<std::int32_t>(f.changed[n + 2]), static_cast<std::int32_t>(f.changed[n + 3])});
        if (whole) changed = {all_of}, one->changed.clear();
        take_pixels(p, changed, content);
        one->changed.append_range(changed);
        if (one->changed.size() > kMostRects) one->changed = {all_of};
        one->newest = f.number, one->fresh = true;
        if (std::exchange(one->grey, false)) one->changed = {all_of};
        shows(f.surface, *one);
    }
    // The newest there is, where the last one was seen.
    void shows(std::uint32_t, One& one) {
        if (!one.fresh || !one.window->ready()) return;
        const auto& state = one.window->state();
        if (!one.grey && one.size != state.size) return void(one.fresh = false);    // another is on its way
        if (one.grey && one.picture.width == 0) return;
        auto canvas = one.window->next();
        if (!canvas) return;
        one.fresh = false, one.shows = one.newest;
        if (one.grey) return dims(one, *canvas), one.window->show();
        const auto copy = [&](const Rect& r) {
            for (auto y = r.y; y < r.y + r.height; ++y) std::ranges::copy(one.picture.row(r.x, y, r.width), canvas->row(static_cast<std::uint32_t>(y)) + r.x);
        };
        for (const auto& r : canvas->stale) copy({r.x, r.y, r.width, r.height});
        std::ranges::for_each(one.changed, copy);
        one.window->show(std::exchange(one.changed, {}) | std::views::transform([](const Rect& r) { return opensal::Rect{r.x, r.y, r.width, r.height}; }) | std::ranges::to<std::vector>());
    }
    // The last picture, half as bright and without its colours.
    static void dims(One& one, const osal::client::Canvas& to) {
        for (std::uint32_t y = 0; y < to.height; ++y) {
            const auto row = std::span(to.row(y), to.width);
            std::ranges::fill(row, kGround);
            if (y >= one.picture.height) continue;
            const auto from = one.picture.row(0, static_cast<std::int32_t>(y), static_cast<std::int32_t>(std::min(one.picture.width, to.width)));
            std::ranges::transform(from, row.begin(), [](std::uint32_t p) {
                const auto grey = ((p >> 16 & 0xff) * 54 + (p >> 8 & 0xff) * 183 + (p & 0xff) * 19) >> 8, v = grey / 2 + 0x35;
                return 0xff000000 | v << 16 | v << 8 | v;
            });
        }
    }

    std::shared_ptr<Memory> laid(Content content) {
        auto memory = Memory::share(surfaces, content.size());
        if (!memory) return nullptr;
        std::ranges::copy(content, (*memory)->bytes().begin());
        return *std::move(memory);
    }
    void take(surface::Icon i, Content content) {
        auto* const one = at(i.surface);
        if (!one || i.side == 0 || content.empty()) return;
        one->icon = laid(content);
        if (one->icon) i.memory = one->icon->id(), i.offset = 0, surfaces->say(i);
    }
    void take(surface::Cursor c, Content content) {
        auto* const one = at(c.surface);
        if (!one) return;
        auto before = std::move(one->cursor);
        if (!content.empty() && (one->cursor = laid(content))) c.memory = one->cursor->id(), c.offset = 0;
        else c.memory = 0;
        surfaces->say(c);
    }
    // Somebody here pasted what the program had offered.
    void take(const surface::Give& g, Content content) { client::give(*surfaces, surface::Ask{g.number, g.type, 0}, g.there ? std::optional(content) : std::nullopt); }
    void take(const surface::Offer& o, Content) {
        if (o.place != surface::Place::clipboard) throw Misfit{"a program offers for the clipboard alone"};
        auto offer = o;
        std::erase(offer.types, std::string(surface::kFiles));
        surfaces->say(offer);
    }
    void take(const surface::Drag&, Content) {}
    void take(const surface::Stay&, Content) {}    // said here already
    void take(const surface::Speaks&, Content) {}
    // Files go to the program by what they hold (10.5), and nothing that it would write comes back.
    void take(const surface::Pick& p, Content) {
        if (p.what == surface::What::directory || p.what == surface::What::save) say(surface::File{.number = p.number});
        else surfaces->say(p);
    }
    template <class M> void take(const M& m, Content) {
        constexpr bool passes = std::same_as<M, surface::Title> || std::same_as<M, surface::Limits> || std::same_as<M, surface::Resize> || std::same_as<M, surface::Become>
                             || std::same_as<M, surface::Areas> || std::same_as<M, surface::Menu> || std::same_as<M, surface::Hold>
                             || std::same_as<M, surface::Typing> || std::same_as<M, surface::Ask>;
        if constexpr (!passes) throw Misfit{std::format("a program says no message {}", M::kNumber)};
        else if constexpr (requires { m.surface; }) {
            if (at(m.surface)) surfaces->say(m);
        } else surfaces->say(m);
    }

    // ── what is said here ───────────────────────────────────────────

    void hear(surface::Message& message, std::vector<link::Held>& handles) {
        std::visit([&](const auto& m) { on(m, handles); }, message);
    }
    using Handles = std::vector<link::Held>;

    template <class M> void on(const M& m, Handles&) {
        if constexpr (std::same_as<M, surface::Key> || std::same_as<M, surface::Pointer> || std::same_as<M, surface::Wheel> || std::same_as<M, surface::Moved> || std::same_as<M, surface::Touch>
                      || std::same_as<M, surface::Pen> || std::same_as<M, surface::Text> || std::same_as<M, surface::Looks> || std::same_as<M, surface::Ask> || std::same_as<M, surface::Offer>) say(m);
    }
    void on(const provider::Ended& e, Handles&) { ends(Ended::surfaces, e.reason); }
    void on(const surface::State& s, Handles&) {
        auto* const one = at(s.surface);
        if (!one) return;
        const bool other = one->window->state().size != s.size;
        one->window->hear(s);
        say(s);
        if (other && one->grey) one->fresh = true;
        shows(s.surface, *one);
    }
    void on(const surface::Shown& s, Handles&) {
        auto* const one = at(s.surface);
        if (!one || !one->window->waits()) return;
        one->window->hear(s);
        if (const auto number = std::exchange(one->shows, 0); number && !one->grey) say(surface::Shown{s.surface, number, s.when});
        shows(s.surface, *one);
    }
    void on(const Gone& g, Handles&) {
        auto* const one = at(g.number);
        if (!one) return;
        one->window->hear(g);
        all.erase(g.number);
        say(g);
        nobody();
    }
    void on(const surface::Asked& a, Handles&) {
        // Whether the program answers is seen where it is, and nobody here is to think that it does not because the way is long.
        if (line) return surfaces->say(surface::Stay{a.surface}), say(a);
        all.erase(a.surface);    // whoever would answer is not there
        nobody();
    }
    void nobody() {
        if (!line && all.empty()) ends(Ended::person, "the windows were closed while the program was not reached");
    }
    void on(const surface::Give& g, Handles& handles) {
        auto       what = client::content(g, handles);
        const bool there = what && what->size() <= kMostContent;
        const auto bytes = there ? what->size() : 0;
        say(Carried{surface::Give{g.number, g.type, there, bytes}, there ? *std::move(what) : std::vector<std::byte>{}});
    }
    void on(const surface::Files& f, Handles& handles) {
        for (const auto& [name, held] : std::views::zip(f.names, handles))
            if (auto what = read(held)) files.push_back({f.number, name, true, what->size()}), contents.push_back(*std::move(what));
        if (f.more) return;
        if (files.empty()) files.push_back({f.number, {}, false, 0}), contents.emplace_back();
        files.back().more = false;
        for (auto&& [file, content] : std::views::zip(files, contents)) say(Carried{std::move(file), std::move(content)});
        files.clear(), contents.clear();
    }
};

Relay::Relay(std::unique_ptr<State> state) : s_{std::move(state)} {}
Relay::~Relay() {
    s_->line.reset(), s_->all.clear();
    if (s_->surfaces) s_->surfaces->end();
}
const std::string& Relay::why() const { return s_->why; }

std::expected<std::unique_ptr<Relay>, std::string> Relay::upon(link::Provider surfaces, Options options) {
    auto state = std::make_unique<State>();
    state->options = std::move(options);
    auto met = Surfaces::at(std::move(surfaces), [s = state.get()] { s->ring(); });
    if (!met) return std::unexpected(met.error());
    state->surfaces = *std::move(met);
    state->until = now() + static_cast<std::uint64_t>(state->options.keeps.count());
    return std::unique_ptr<Relay>{new Relay{std::move(state)}};
}

void Relay::take(std::shared_ptr<Way> way) {
    {
        const std::lock_guard held{s_->mutex};
        std::swap(s_->next, way);
    }
    if (way) way->shut();    // one that nobody was met by
    s_->ring();
}
void Relay::end() {
    {
        const std::lock_guard held{s_->mutex};
        s_->asked = true;
    }
    s_->ring();
}

Relay::Ended Relay::run() {
    auto& s = *s_;
    while (!s.over) {
        s.rest();
        std::shared_ptr<Way> way;
        {
            const std::lock_guard held{s.mutex};
            way = std::exchange(s.next, nullptr);
            if (s.asked) s.ends(Ended::asked, "the windows were taken away here");
        }
        if (s.over) break;
        if (way) s.meets(std::move(way));
        std::vector<link::Held> handles;
        while (!s.over) {
            auto message = s.surfaces->next(&handles);
            if (!message) break;
            s.hear(*message, handles);
            handles.clear();
        }
        if (!s.over && s.surfaces->over()) s.ends(Ended::surfaces, "whoever shows windows here is gone");
        try {
            while (!s.over && s.line) {
                const auto carried = s.line->next();
                if (!carried) break;
                s.hear(*carried);
            }
        } catch (const Misfit& misfit) { s.ends(Ended::wrong, misfit.reason); }
        if (!s.over && s.line && s.line->over()) {
            if (const auto why = s.line->why(); !why.empty()) s.ends(Ended::wrong, why);
            else if (s.breaks(); s.options.broken) s.options.broken();
        }
        const auto at = now();
        if (!s.over && s.until && at >= *s.until) s.ends(Ended::unreachable, "the program is not reached any more");
        if (!s.over && s.again && at >= *s.again) {
            s.again.reset();
            std::erase_if(s.all, [](const auto& one) { return !one.second.again; });
        }
    }
    if (s.line && *s.over != Ended::program) {
        s.say(provider::Ended{s.why});
        s.line->finish(std::chrono::seconds{1});
    }
    s.line.reset(), s.all.clear();
    return *s.over;
}

}  // namespace osal::far
