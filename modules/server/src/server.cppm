// osal.server: the surfaces of one program (opensal), each upon a display that is asked for (openhal §6.7). The rules of opensal
// are here and nowhere else: what a person's act is needed for, what a confined program is given, where a popup goes, what is
// believed of a program. Whose the displays are it does not know.
export module osal.server;

import std;
export import opensal.surface;
export import osal.stage;

export namespace osal {

namespace surface = opensal::surface;

// Who may read what the program means (opensal §13, the part `subject`). Whoever serves the program makes one and gives it to
// `serve`; from then on it says what the program speaks, and brings one who reads. Asked from any thread.
class Readers {
public:
    // `changed`: what the program speaks is another, or it is gone; on the thread that serves.
    explicit Readers(std::function<void()> changed = {});
    ~Readers();
    struct Speaks {
        std::string                          protocol;    // empty: it has no subject
        std::map<std::uint32_t, std::string> nodes;       // whose picture each surface is
    };
    Speaks speaks() const;
    // The reader's end of a connection whose other is the program's. The program is told who reads, and the most they may do.
    std::expected<std::shared_ptr<link::End>, std::string> bring(std::string who, surface::May most);

    struct State;                                     // `serve` has it too
    const std::shared_ptr<State>& state() const { return state_; }

private:
    std::shared_ptr<State> state_;
};

// Where a person sees the program, which may be another place while it runs, or none (opensal §3.9). Whoever serves the program
// makes one and gives it to `serve`; without one it is seen where it began, and ends with that place. Asked from any thread.
class Showing {
public:
    // `lost`: the displays it was upon are gone of themselves, and why; it is upon none now. On the thread that serves.
    explicit Showing(std::function<void(std::string_view why)> lost = {});
    ~Showing();
    // Upon these from now on. They are raised, on the thread that asks, before it leaves those it is upon: where they cannot be,
    // nothing changes.
    std::expected<void, std::string> upon(const Raise& raise);
    // Upon none: the program goes on, and nobody sees it.
    void upon_none();
    bool is() const;                                  // upon some, or about to be

    struct State;                                     // `serve` has it too
    const std::shared_ptr<State>& state() const { return state_; }

private:
    std::shared_ptr<State> state_;
};

struct Manner {
    // The name of where the program runs, for one that is confined (opensal §5.3); empty for one that is not.
    std::string confined;
    // The parts it was given; none: all that are there.
    std::vector<std::string> parts;
    // Who reads the program's subject; none: nobody does, and the part is not there.
    std::shared_ptr<Readers> readers;
    // Where it is seen, if that may change. The program is then told of every part, and `raise` may be none.
    std::shared_ptr<Showing> showing;
};

enum class Ended : std::uint8_t { program_gone, program_wrong, person, no_displays };

// Until one of the two is gone; where the displays may change, until the program is.
Ended serve(std::shared_ptr<link::End> program, const Raise& raise, const Manner& manner = {});

// The display a surface lies on.
constexpr std::uint32_t display_of(std::uint32_t surface) { return display::kAskedFor + surface; }

}  // namespace osal

module :private;

import openhal.link.talk;
import openkal.conn;
import openkal.types;
import opensal.keys;
import osal.acts;
import osal.signs;

namespace osal {

using link::Misfit, link::now;
using namespace opensal::surface;
namespace dis = openhal::display::is;
namespace ev = openhal::input::ev;
namespace is = opensal::is;
namespace keys = opensal::keys;
namespace part = opensal::part;
using openhal::input::Event;
using provider::Gone;

namespace {

constexpr std::uint32_t kMostSide = 16384, kMostIcon = 1024;
constexpr auto kAsks = dis::maximised | dis::whole_screen | dis::put_away;    // what a program may ask of these
constexpr auto kOutside = static_cast<std::uint32_t>(-static_cast<std::int32_t>(opensal::fine(1)));    // of a surface, where a button that is let go presses nothing
constexpr std::uint64_t kSecond = 1'000'000'000, kAnswers = 5 * kSecond, kNamed = 5 * kSecond, kAsksPaste = 15 * kSecond;
constexpr std::uint64_t kTheirs = 1ull << 63;    // the first number of a reader the displays bring: others are numbered by who brings them
constexpr std::string_view kLetsGo = "ctrl+alt+esc";

// A picture that is laid again where the program comes to be shown.
struct Picture {
    std::uint32_t          width { 0 }, height { 0 }, hot_x { 0 }, hot_y { 0 };
    std::vector<std::byte> pixels;
};

struct Surface {
    std::uint32_t              number { 0 }, of { 0 };
    bool                       modal { false }, popup { false }, bordered { true };
    std::string                title;
    std::uint32_t              width { 0 }, height { 0 };           // logical, where it does not have all of the screen
    bool                       out { true };                        // it has no display yet, or none any more
    display::Display           on;                                  // its display, as last told
    std::uint32_t              stands { 0 };                        // and its state's flags
    display::State             room;
    State                      told;
    std::optional<std::uint64_t> asked;                            // when a person closed it, until the program answers
    bool                       silent { false };                    // for longer than that takes
    bool                       waits { false };                     // the program waits until its last frame is shown
    bool                       laid { false }, again { false };     // one is with the display; and it is not the one that is waited for
    std::optional<Frame>       last;                                // the last one of the size it has
    std::uint64_t              frame { 0 };                         // the number of the one that is waited for
    std::optional<Resize>      resize;                              // asked for while it was out
    Typing                     typing;
    bool                       composes { false }, named { false };
    std::optional<Picture>     icon, pointer;
    std::string                cursor;
    Limits                     limits;
    std::vector<std::uint32_t> areas;
    std::optional<std::uint32_t> pressed;                          // the area a button went down in, whose this side is
    bool there() const { return told.size != 0; }
};

// A finger or a pen, as the axes of its device last had it.
struct Contact {
    std::int32_t id { -1 }, x { 0 }, y { 0 }, pressure { 0 };
    bool begun { false }, changed { false };
};
struct Device {
    input::Capabilities      can;
    std::int32_t             x { 0 }, y { 0 };
    bool                     arrives { false };                     // it came to a display, and where is not known yet
    std::uint32_t            over { 0 };                            // the surface that was told that it came,
    std::set<std::uint32_t>  pressed;                               // and of these buttons
    std::map<std::int32_t, Contact> fingers;
    std::int32_t             slot { 0 }, pressure { 0 }, tilt_x { 0 }, tilt_y { 0 };
    std::uint32_t            pen { 0 };
    bool                     near { false };
};

// What there is to have, of the clipboard or of what a person drags. The number is this side's: two places may give the same one.
struct There {
    std::uint64_t            number { 0 }, theirs { 0 };
    std::vector<std::string> types;
};
// Of what the program asked for, and has not been given.
struct Awaited {
    std::uint64_t number { 0 }, theirs { 0 };
    std::string   type;
};
// What a person is asked to choose for a window: the program's number, and the displays'.
struct Picked {
    std::uint64_t number { 0 };
    std::uint32_t surface { 0 };
    std::uint64_t theirs { 0 };
};

// A display of this side's own, which lies upon one of the program's. Its number is beyond those a program may use.
struct Own {
    std::uint32_t                 of { 0 };
    bool                          pastes { false };                 // it is the button that does
    Sign                          sign;
    std::uint64_t                 until { 0 };
    std::shared_ptr<link::Shared> memory;
    std::uint32_t                 memory_number { 0 };
};

// Rung from any thread when there is something to hear. It is held by whoever rings it too: one who was about to when the
// conversation ended rings it for nobody.
class Bell {
public:
    void ring() {
        {
            const std::lock_guard held{mutex_};
            rung_ = true;
        }
        changed_.notify_all();
    }
    // Until it is rung, or it is `due`.
    void wait(std::optional<std::uint64_t> due) {
        std::unique_lock held{mutex_};
        if (!due) changed_.wait(held, [&] { return rung_; });
        else if (const auto at = now(); at < *due) changed_.wait_for(held, std::chrono::nanoseconds{*due - at}, [&] { return rung_; });
        rung_ = false;
    }

private:
    std::mutex              mutex_;
    std::condition_variable changed_;
    bool                    rung_ { false };
};

}  // namespace

struct Readers::State {
    std::mutex            mutex;
    std::function<void()> changed, wake;                                   // `wake`: whoever serves says what waits
    Speaks                now;
    std::uint64_t         last { 0 };
    std::vector<std::pair<Reader, link::Held>> waits;                      // the program's end goes with it
};
Readers::Readers(std::function<void()> changed) : state_{std::make_shared<State>()} { state_->changed = std::move(changed); }
Readers::~Readers() = default;
Readers::Speaks Readers::speaks() const {
    const std::lock_guard held{state_->mutex};
    return state_->now;
}
std::expected<std::shared_ptr<link::End>, std::string> Readers::bring(std::string who, May most) {
    kal_conn ours{}, theirs{};
    if (kal_conn_pair(kal::conn::messages_with_handles.bits, &ours, &theirs) != kal_ok) return std::unexpected("no connection can be made");
    auto                  end = std::make_shared<link::End>(ours.h);
    link::Held            other{kal_handle{kal::kind::conn, theirs.h}};
    std::function<void()> wake;
    {
        const std::lock_guard held{state_->mutex};
        if (state_->now.protocol.empty()) return std::unexpected("the program has no subject that is read");
        if (!state_->wake) return std::unexpected("the program is gone");
        state_->waits.emplace_back(Reader{.number = ++state_->last, .protocol = state_->now.protocol, .who = std::move(who), .most = most}, std::move(other));
        wake = state_->wake;
    }
    wake();
    return end;
}

struct Showing::State {
    mutable std::mutex                           mutex;
    std::function<void(std::string_view)>        lost;
    std::shared_ptr<Bell>                        bell { std::make_shared<Bell>() };
    std::uint64_t                                unit { link::Shared::unit() };    // what the program was told
    bool                                         is { false }, over { false };
    std::optional<std::unique_ptr<Stage>>        next;                             // none: none
};
Showing::Showing(std::function<void(std::string_view)> lost) : state_{std::make_shared<State>()} { state_->lost = std::move(lost); }
Showing::~Showing() = default;
bool Showing::is() const {
    const std::lock_guard held{state_->mutex};
    return state_->is;
}

namespace {

std::expected<std::unique_ptr<Stage>, std::string> raised(const Raise& raise, const std::shared_ptr<Bell>& bell) {
    if (!raise) return std::unexpected("there is no display");
    auto       stage = raise([bell] { bell->ring(); });
    const auto lends = [&](std::string_view part) { return std::ranges::contains((*stage)->parts(), part); };
    if (stage && (!lends(display::part::hosted) || !lends(input::part::input))) return std::unexpected("nobody lends a display here: the provider has none to be asked for, or no input");
    return stage;
}

}  // namespace

std::expected<void, std::string> Showing::upon(const Raise& raise) {
    auto stage = raised(raise, state_->bell);
    if (!stage) return std::unexpected(std::move(stage.error()));
    std::optional<std::unique_ptr<Stage>> before;    // that nobody was ever shown upon; it goes without the lock
    {
        const std::lock_guard held{state_->mutex};
        if (state_->over) return std::unexpected("the program is gone");
        if (state_->unit % (*stage)->memory_unit() != 0) return std::unexpected("its memory is in smaller pieces than these displays take");
        before = std::exchange(state_->next, *std::move(stage)), state_->is = true;
    }
    state_->bell->ring();
    return {};
}
void Showing::upon_none() {
    std::optional<std::unique_ptr<Stage>> before;
    {
        const std::lock_guard held{state_->mutex};
        before = std::exchange(state_->next, std::unique_ptr<Stage>{}), state_->is = false;
    }
    state_->bell->ring();
}

namespace {

class Conversation {
public:
    Conversation(std::shared_ptr<link::End> program, const Raise& raise, const Manner& manner)
        : bell_{manner.showing ? manner.showing->state()->bell : std::make_shared<Bell>()}, end_{program}, manner_{manner}, inbox_{std::move(program), wakes()} {
        auto stage = raised(raise, bell_);
        if (stage) stage_ = *std::move(stage);
        else why_ = stage.error();
        if (auto* const readers = manner_.readers ? manner_.readers->state().get() : nullptr) {
            const std::lock_guard held{readers->mutex};
            readers->wake = wakes();
        }
    }
    ~Conversation() {
        if (manner_.showing) {
            auto&                                 showing = *manner_.showing->state();
            std::optional<std::unique_ptr<Stage>> next;
            const std::lock_guard                 held{showing.mutex};
            next = std::exchange(showing.next, std::nullopt), showing.is = false, showing.over = true;
        }
        if (!manner_.readers) return;
        auto& readers = *manner_.readers->state();
        {
            const std::lock_guard held{readers.mutex};
            readers.wake = {}, readers.now = {}, readers.waits.clear();
        }
        if (readers.changed) readers.changed();
    }
    Conversation(const Conversation&) = delete;
    Conversation& operator=(const Conversation&) = delete;

    Ended run() {
        if (!stage_ && !manner_.showing) return refuse(why_);
        // Where the displays may change, the program has every part, and those that a place lacks are used by nobody there.
        const auto has = [&](std::string_view what) { return manner_.showing || std::ranges::contains(stage_->parts(), what); };
        std::vector<std::string> mine;
        for (const auto p : {part::surface, part::popup, part::picture, part::lock, part::grab, part::touch, part::pen}) mine.emplace_back(p);
        if (manner_.confined.empty()) mine.emplace_back(part::border);
        if (manner_.readers || has(display::part::subject)) mine.emplace_back(part::subject);
        for (const auto& [theirs, ours] : {std::pair{display::part::text, part::text}, {display::part::exchange, part::clipboard}, {display::part::drop, part::drop}, {display::part::pick, part::pick}})
            if (has(theirs)) mine.emplace_back(ours);
        // No handle upon a place comes from another device.
        if (has(display::part::pick) && (manner_.showing || !has(provider::kFar))) mine.emplace_back(part::save);
        parts_ = link::Parts{std::move(mine), manner_.parts};
        auto hello = link::hello({opensal::kInterface}, parts_);
        if (stage_) hello.memory_unit = std::max(hello.memory_unit, stage_->memory_unit()), writes_ = std::ranges::contains(stage_->parts(), display::part::text);
        if (manner_.showing) {
            auto&                 showing = *manner_.showing->state();
            const std::lock_guard held{showing.mutex};
            showing.unit = hello.memory_unit;
            if (!showing.next) showing.is = stage_ != nullptr;
        }
        say(std::move(hello));
        while (!ended_) {
            bool any = false;
            while (!ended_) {
                auto received = inbox_.next();
                if (!received) break;
                any = true;
                hear(*received);
            }
            std::vector<link::Held> handles;
            while (!ended_ && stage_ && !lost_) {
                auto message = stage_->hear(handles);
                if (!message) break;
                any = true;
                std::visit([&](const auto& m) { on(m, handles); }, *message);
                handles.clear();
            }
            if (ended_) break;
            any = brings() || any;
            if (!any && stage_ && stage_->over()) lost_ = "the displays are gone";
            if (lost_) {
                if (!manner_.showing) return over(Ended::no_displays, *lost_);
                loses(*std::exchange(lost_, std::nullopt)), any = true;
            }
            any = goes_elsewhere() || any;
            if (!any && inbox_.over()) return Ended::program_gone;
            if (!any) rest();
            overdue();
        }
        return *ended_;
    }

private:
    // ── this side ───────────────────────────────────────────────────

    std::function<void()> wakes() const {
        return [bell = bell_] { bell->ring(); };
    }
    // Until something has come, or what was put off is due.
    void rest() {
        std::optional<std::uint64_t> due;
        const auto by = [&](std::uint64_t at) { due = std::min(due.value_or(at), at); };
        for (const auto& [n, s] : surfaces_)
            if (s.asked && !s.silent) by(*s.asked + kAnswers);
        for (const auto& [n, o] : own_) by(o.until);
        bell_->wait(due);
    }
    void overdue() {
        const auto at = now();
        for (auto& [n, s] : surfaces_)
            if (s.asked && !s.silent && at >= *s.asked + kAnswers) s.silent = true, dress(s);
        withdraw([&](const Own& o) { return at >= o.until; });
    }

    using Handles = std::vector<link::Held>;

    // ── where the program is shown (opensal §3.9) ───────────────────

    void loses(std::string_view why) {
        auto& showing = *manner_.showing->state();
        {
            const std::lock_guard held{showing.mutex};
            if (!showing.next) showing.is = false;
        }
        leaves();
        if (showing.lost) showing.lost(why);
    }
    bool goes_elsewhere() {
        if (!manner_.showing) return false;
        std::optional<std::unique_ptr<Stage>> next;
        {
            const std::lock_guard held{manner_.showing->state()->mutex};
            next = std::exchange(manner_.showing->state()->next, std::nullopt);
        }
        if (!next) return false;
        leaves();
        stage_ = *std::move(next);
        if (stage_) comes();
        return true;
    }
    // What a person had begun ends, and what this side knows of the place with it.
    void leaves() {
        if (!stage_) return;
        for (const auto& [code, number] : std::exchange(keys_down_, {})) {
            const auto [symbol, held] = keyboard_.strikes(code, 0);
            if (at(number)) say(Key{number, 0, now(), Press::up, code, symbol, held});
        }
        keyboard_ = {}, acts_.end(), swallowed_ = 0;
        for (auto& [n, d] : devices_) lets_all_go(d);
        devices_.clear();

        std::vector<std::uint32_t> popups;
        for (auto& [n, s] : surfaces_)
            if (s.popup) popups.push_back(n);
        for (const auto n : popups)
            if (at(n)) goes(n, "the window it was beside is shown elsewhere", false);
        for (auto& [n, s] : surfaces_) {
            if (std::exchange(s.composes, false)) say(Text{n, false, {}, 0, 0});
            if (!(s.stands & (dis::maximised | dis::whole_screen)) && s.there()) s.width = s.told.width, s.height = s.told.height;
            s.out = true, s.laid = s.again = s.named = false, s.pressed.reset(), s.room = {};
            // Its memory was forgotten while these displays had it: no other will show it, and who waits for that is told.
            if (!s.last && std::exchange(s.waits, false)) say(Shown{n, s.frame, 0});
            const auto flags = s.told.flags & ~(is::typed_to | is::seen | is::pointer_held | is::keys_held);
            if (std::exchange(s.told.flags, flags) != flags && s.there()) say(s.told);
        }
        typed_to_ = pointed_ = 0;

        no_paste();
        for (const auto& a : std::exchange(awaited_, {})) say(Give{a.number, a.type, false, 0});
        for (const auto& p : std::exchange(picked_, {})) say(Files{p.number, {}, false});
        if (over_) say(Offer{.place = Place::over, .number = over_->number, .surface = over_on_});
        over_.reset(), dropped_.reset(), asked_.clear(), mine_ = {};
        clipboard_ = told_of_ ? There{.number = ++last_there_} : There{};    // what was told of is not there any more

        own_.clear(), leaving_.clear();
        stage_.reset();
    }
    void lets_all_go(Device& d) {
        const auto when = now();
        if (at(d.over)) {
            for (const auto button : d.pressed) say(Pointer{d.over, 0, when, Does::lets_go, kOutside, kOutside, button, 0});
            say(Pointer{d.over, 0, when, Does::leaves, kOutside, kOutside, 0, 0});
        }
        const auto* const s = upon(d.can.display);
        if (!s || !s->there()) return;
        const auto as_pointer_leaves = [&] {
            say(Pointer{s->number, 0, when, Does::lets_go, kOutside, kOutside, ev::left, 0});
            say(Pointer{s->number, 0, when, Does::leaves, kOutside, kOutside, 0, 0});
        };
        for (const auto& [slot, f] : d.fingers) {
            if (!f.begun) continue;
            if (parts_.states(part::touch)) say(Touch{s->number, 0, when, Does::leaves, static_cast<std::uint32_t>(slot), kOutside, kOutside, 0});
            else if (slot == 0) as_pointer_leaves();
        }
        const bool tip = (d.pen & pen::touches) != 0;
        if (d.near && parts_.states(part::pen)) {
            if (tip) say(Pen{s->number, 0, when, Does::lets_go, kOutside, kOutside, 0, 0, 0, d.pen & ~pen::touches});
            say(Pen{s->number, 0, when, Does::leaves, kOutside, kOutside, 0, 0, 0, d.pen & ~pen::touches});
        } else if (d.near && tip) as_pointer_leaves();
    }
    // The new displays know nothing yet: they are given the memory, and asked for the windows, each after the one it is of.
    void comes() {
        writes_ = std::ranges::contains(stage_->parts(), display::part::text);
        for (const auto& [theirs, ours] : memory_numbers_) {
            const auto memory = memories_.at(theirs);
            lay(provider::Memory{ours, memory->size()}, std::span(&memory->file(), 1));
        }
        const auto opens = [&](this const auto& self, std::uint32_t of) -> void {
            for (const auto& [n, s] : surfaces_)
                if (s.of == of) open(s), self(n);
        };
        opens(0);
    }
    void open(const Surface& s) {
        lay(display::Open{.display = display_of(s.number), .title = titled(s), .width = s.width, .height = s.height, .framed = s.bordered,
                          .as = !s.of ? display::As::window : s.modal ? display::As::modal : display::As::dialog, .of = s.of ? display_of(s.of) : 0});
        if (spoken_.contains(s.number)) means(s.number);
    }
    // A surface has its display at the other place: it is given all that it had.
    void settles(Surface& s) {
        auto set = as_it_stands(s);
        if (const auto resize = std::exchange(s.resize, std::nullopt)) set.width = std::min(pixels(s, resize->width), kMostSide), set.height = std::min(pixels(s, resize->height), kMostSide);
        with_picture(s.icon, [&](std::uint32_t memory) {
            if (memory) set.icon = memory, set.icon_side = s.icon->width;
            lay(set);
        });
        if (!s.areas.empty()) lay_areas(s);
        if (s.typing.wanted) lay_typing(s);
        with_picture(s.pointer, [&](std::uint32_t memory) {
            if (memory) lay(display::Pointer{.display = display_of(s.number), .memory = memory, .width = s.pointer->width, .height = s.pointer->height, .hot_x = s.pointer->hot_x, .hot_y = s.pointer->hot_y});
            else if (!s.cursor.empty()) lay(display::Pointer{.display = display_of(s.number), .name = s.cursor == "none" ? "" : s.cursor});
        });
    }
    // A picture that was kept, in memory of this side's own for as long as it is spoken of; 0 where there is none.
    void with_picture(const std::optional<Picture>& picture, const std::function<void(std::uint32_t)>& does) {
        const auto unit = std::max(stage_ ? stage_->memory_unit() : 0, link::Shared::unit());
        const auto memory = picture ? link::Shared::make((picture->pixels.size() + unit - 1) / unit * unit) : std::unexpected(std::string{});
        if (!memory) return does(0);
        std::ranges::copy(picture->pixels, (*memory)->bytes().begin());
        const auto number = ++last_memory_;
        lay(provider::Memory{number, (*memory)->size()}, std::span(&(*memory)->file(), 1));
        does(number);
        lay(provider::Forget{number});
    }
    // What a program shows once, and may paint over afterwards; kept where the displays may change.
    std::optional<Picture> kept(std::uint32_t memory, std::uint64_t offset, std::uint32_t width, std::uint32_t height, std::uint32_t hot_x = 0, std::uint32_t hot_y = 0) const {
        if (!manner_.showing) return std::nullopt;
        Picture p{width, height, hot_x, hot_y, std::vector<std::byte>(std::size_t{width} * height * 4)};
        if (!memories_.at(memory)->read(offset, p.pixels)) throw Misfit{"a memory is shorter than was said"};
        return p;
    }

    // ── the program's subject (opensal §13) ─────────────────────────

    void take(const Speaks& s, Handles&) {
        if (!parts_.states(part::subject)) return;
        if (s.protocol.size() > 256 || s.node.size() > 1024) throw Misfit{"what a program speaks has no such name"};
        if (s.protocol.empty()) {
            protocol_.clear();
            for (const auto& [number, node] : std::exchange(spoken_, {})) means(number);
        } else if (!s.surface || at(s.surface)) {
            // A program speaks one protocol: with another, every picture of it is told of anew.
            const bool other = std::exchange(protocol_, s.protocol) != s.protocol;
            if (s.surface) spoken_[s.surface] = s.node;
            for (const auto& [number, node] : spoken_)
                if (other || number == s.surface) means(number);
        }
        if (!manner_.readers) return;
        auto& readers = *manner_.readers->state();
        {
            const std::lock_guard held{readers.mutex};
            if (s.protocol.empty()) readers.now = {};
            else {
                readers.now.protocol = s.protocol;
                if (s.surface && !at(s.surface)) return;
                if (s.surface || !s.node.empty()) readers.now.nodes[s.surface] = s.node;
            }
        }
        if (readers.changed) readers.changed();
    }
    // A person who cannot see has their system read to them (openhal 6.19): it is told what each picture is of, ...
    void means(std::uint32_t number) {
        if (!stage_ || !std::ranges::contains(stage_->parts(), display::part::subject)) return;
        const auto spoken = spoken_.find(number);
        lay(display::Speaks{.display = display_of(number), .protocol = spoken == spoken_.end() ? std::string() : protocol_, .node = spoken == spoken_.end() ? std::string() : spoken->second});
    }
    // ... and who reads there is brought to the program, as the person at the displays. What passes is theirs and the program's.
    void on(const display::Reader& reader, Handles& handles) {
        if (handles.size() != 1 || reader.protocol.empty() || reader.protocol != protocol_) return;
        say(Reader{.number = kTheirs + ++last_reader_, .protocol = reader.protocol, .who = "person", .most = static_cast<May>(reader.most)}, handles);
    }
    bool brings() {
        if (!manner_.readers) return false;
        std::vector<std::pair<Reader, link::Held>> waits;
        {
            const std::lock_guard held{manner_.readers->state()->mutex};
            waits = std::exchange(manner_.readers->state()->waits, {});
        }
        for (const auto& [reader, end] : waits) say(reader, std::span(&end, 1));
        return !waits.empty();
    }

    void say(const Message& message, std::span<const link::Held> handles = {}) {
        if (!end_->send(encode(message), handles)) ended_ = Ended::program_gone;
    }
    Ended over(Ended how, std::string reason) {
        say(provider::Ended{std::move(reason)});
        return *(ended_ = how);
    }
    Ended refuse(std::string reason) {
        end_->send(encode(provider::Refused{{std::move(reason)}}));
        return Ended::no_displays;
    }
    void lay(const display::Message& message, std::span<const link::Held> handles = {}) {
        if (stage_) stage_->say(message, handles);
    }

    Surface* at(std::uint32_t number) {
        const auto found = surfaces_.find(number);
        return found == surfaces_.end() ? nullptr : &found->second;
    }
    // The one that lies on a display, whose last one of that number is not still on its way out.
    Surface* upon(std::uint32_t d) { return d < display::kAskedFor || leaving_.contains(d) ? nullptr : at(d - display::kAskedFor); }

    static std::uint32_t pixels(const Surface& s, std::uint32_t logical) { return logical == 0 ? 0 : opensal::device(logical, s.on.density); }
    static std::uint32_t place(const Surface& s, std::uint32_t logical) {
        return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(static_cast<double>(static_cast<std::int32_t>(logical)) * s.on.density / opensal::kDensity)));
    }

    // ── what a program says ─────────────────────────────────────────

    void hear(link::Received& received) {
        try {
            const auto message = decode(received.bytes);
            if (!message) throw Misfit{message.error()};
            if (handles_of(*message) != received.handles.size()) throw Misfit{"a message came with another number of handles than it says"};
            std::visit([&](const auto& m) { take(m, received.handles); }, *message);
        } catch (const Misfit& misfit) { over(Ended::program_wrong, misfit.reason); }
    }

    void sized(std::uint32_t width, std::uint32_t height, std::uint32_t most = kMostSide) {
        if (width == 0 || height == 0 || width > most || height > most) throw Misfit{std::format("nothing is {} by {}", width, height)};
    }
    // Whether there is room for one more by this number; what it cannot be ends the conversation.
    bool comes(std::uint32_t number, std::uint32_t width, std::uint32_t height) {
        if (number == 0 || number > opensal::kMostNumber || surfaces_.contains(number)) throw Misfit{std::format("a surface cannot have the number {}", number)};
        sized(width, height);
        if (surfaces_.size() < opensal::kMostSurfaces) return true;
        say(Gone{number, std::format("a program has at most {} surfaces", opensal::kMostSurfaces)});
        return false;
    }

    void take(const Open& o, Handles&) {
        if (!comes(o.surface, o.width, o.height)) return;
        const auto* other = o.of ? at(o.of) : nullptr;
        if (o.of && (!other || other->popup)) return say(Gone{o.surface, "the window it is a dialog of is not there"});
        auto& s = surfaces_.emplace(o.surface, Surface{.number = o.surface, .of = o.of, .modal = o.modal, .bordered = o.bordered || !parts_.states(part::border), .title = o.title,
                                                       .width = o.width, .height = o.height}).first->second;
        if (stage_) return open(s);
        // Nobody sees it, and it has the size it asked for.
        s.told = {.surface = s.number, .size = 1, .width = s.width, .height = s.height, .wide = std::min(pixels(s, s.width), kMostSide), .high = std::min(pixels(s, s.height), kMostSide),
                  .density = s.on.density, .flags = s.bordered ? is::bordered : 0u};
        say(s.told);
    }

    void take(const Pop& p, Handles&) {
        if (!parts_.states(part::popup) || !comes(p.surface, p.width, p.height)) return;
        const auto* of = at(p.of);
        if (!of || !of->there()) return say(Gone{p.surface, "what it pops up beside is not there"});
        if (!attended(p.of)) return say(Gone{p.surface, "a person is not at what it pops up beside"});
        const auto logical = [&](std::uint32_t device) { return static_cast<std::int32_t>(std::floor(static_cast<double>(static_cast<std::int32_t>(device)) * opensal::kDensity / of->on.density)); };
        static constexpr std::int32_t kFar = 1 << 20;
        const auto& r = of->room;
        const opensal::Rect room = r.room_width == 0 ? opensal::Rect{-kFar, -kFar, 2 * kFar, 2 * kFar}
                                                     : opensal::Rect{logical(r.room_x), logical(r.room_y), logical(r.room_width), logical(r.room_height)};
        const auto near = [](std::uint32_t v) { return std::clamp(static_cast<std::int32_t>(v), -kFar, kFar); };
        const auto size = [](std::uint32_t v) { return static_cast<std::int32_t>(std::min<std::uint32_t>(v, kFar)); };
        const auto to = opensal::placed({near(p.x), near(p.y), size(p.wide), size(p.high)}, p.side, size(p.width), size(p.height), room);
        const auto as = p.takes == Takes::keys ? display::As::menu : p.takes == Takes::pointer ? display::As::list : display::As::tip;
        lay(display::Open{.display = display_of(p.surface), .width = p.width, .height = p.height, .framed = false, .as = as, .of = display_of(p.of),
                          .x = place(*of, static_cast<std::uint32_t>(to.x)), .y = place(*of, static_cast<std::uint32_t>(to.y))});
        surfaces_.emplace(p.surface, Surface{.number = p.surface, .of = p.of, .popup = true, .bordered = false});
    }
    // Whether a person types to it or points at it, or at what it popped up from or beside it.
    bool attended(std::uint32_t number) {
        const auto root = [&](std::uint32_t n) {
            for (const auto* s = at(n); s && s->popup; s = at(n)) n = s->of;
            return n;
        };
        const auto family = root(number);
        return (typed_to_ && root(typed_to_) == family) || (pointed_ && root(pointed_) == family);
    }

    void take(const Shut& shut, Handles&) {
        if (!at(shut.surface)) return;
        lay(display::Shut{display_of(shut.surface)});    // and with it what is of it
        goes(shut.surface, {}, false);
    }
    // What is of one goes before it. `gone`: its display has gone already.
    void goes(std::uint32_t number, std::string_view why, bool gone) {
        std::vector<std::uint32_t> with;
        for (const auto& [n, s] : surfaces_)
            if (s.of == number) with.push_back(n);
        for (const auto n : with) goes(n, "what it was of has gone", false);
        withdraw([&](const Own& o) { return o.of == number; });
        for (const auto& p : picked_) if (p.surface == number) say(Files{p.number, {}, false});
        std::erase_if(picked_, [&](const Picked& p) { return p.surface == number; });
        surfaces_.erase(number), spoken_.erase(number);
        if (!gone && stage_) ++leaving_[display_of(number)];
        if (typed_to_ == number) typed_to_ = 0;
        if (pointed_ == number) pointed_ = 0;
        if (!why.empty()) say(Gone{number, std::string(why)});
    }

    void take(const provider::Memory& m, Handles& handles) {
        // Its file is kept where the displays may change, for those that come.
        if (manner_.showing) memories_.keep(m, handles);
        else memories_.take(m, handles, link::Memories::Use::hands_on);
        const auto number = memory_numbers_[m.memory] = ++last_memory_;
        lay(provider::Memory{number, m.bytes}, manner_.showing ? std::span(&memories_.at(m.memory)->file(), 1) : std::span<const link::Held>(handles));
    }
    void take(const provider::Forget& f, Handles&) {
        memories_.forget(f);
        for (auto& [n, s] : surfaces_)
            if (s.last && s.last->memory == f.memory) lets_go_of_last(s);
        lay(provider::Forget{memory_numbers_.extract(f.memory).mapped()});
    }
    // The number the displays know the memory of a picture by, which lies within it.
    std::uint32_t picture(std::uint32_t memory, std::uint64_t offset, std::uint32_t stride, std::uint32_t width, std::uint32_t height) {
        if (!display::lies_within(memories_.at(memory)->size(), offset, stride, width, height)) throw Misfit{std::format("a picture does not lie within memory {}", memory)};
        return memory_numbers_.at(memory);
    }

    void take(const Frame& f, Handles&) {
        picture(f.memory, f.offset, f.stride, f.width, f.height);
        if (f.changed.size() % 4 != 0) throw Misfit{"what changed is not told in rectangles"};
        auto* const s = at(f.surface);
        if (!s) return;
        if (s->waits) throw Misfit{std::format("a frame of surface {} came before the last one was shown", f.surface)};
        // It was drawn for another size than the surface has by now (opensal §3.2).
        if (f.size != s->told.size || f.width != s->told.wide || f.height != s->told.high) return say(Shown{f.surface, f.number, 0});
        s->waits = true, s->last = f, s->frame = f.number;
        if (!s->out && !s->laid) show(*s, f.changed);
    }
    void show(Surface& s, std::vector<std::uint32_t> changed) {
        const auto& f = *s.last;
        s.laid = true, s.again = !s.waits;
        lay(display::Frame{display_of(f.surface), f.number, picture(f.memory, f.offset, f.stride, f.width, f.height), f.offset, f.stride, f.width, f.height, std::move(changed)});
    }
    // It cannot be shown any more, and who waits for that is told.
    void lets_go_of_last(Surface& s) {
        const auto last = std::exchange(s.last, std::nullopt);
        if (last && s.waits && (!s.laid || s.again)) s.waits = false, say(Shown{s.number, last->number, 0});
    }

    void take(const Title& t, Handles&) {
        if (auto* const s = at(t.surface)) s->title = t.title, dress(*s);
    }
    void take(const Icon& i, Handles&) {
        std::uint32_t memory = 0;
        if (i.memory) sized(i.side, i.side, kMostIcon), memory = picture(i.memory, i.offset, i.side * 4, i.side, i.side);
        if (auto* const s = at(i.surface); s && !s->popup && memory) {
            s->icon = kept(i.memory, i.offset, i.side, i.side);
            if (s->out && s->there()) return;
            auto set = as_it_stands(*s);
            set.icon = memory, set.icon_offset = i.offset, set.icon_side = i.side;
            lay(set);
        }
    }
    void take(const Limits& l, Handles&) {
        for (const auto side : {l.least_width, l.least_height, l.most_width, l.most_height})
            if (side > kMostSide) throw Misfit{"a surface cannot have this size"};
        if (auto* const s = at(l.surface)) s->limits = l, dress(*s);
    }
    void take(const Resize& r, Handles&) {
        sized(r.width, r.height);
        if (auto* const s = at(r.surface)) {
            if (s->out && s->there()) return void(s->resize = r);    // it is asked for where the surface comes to be shown
            auto set = as_it_stands(*s);
            set.width = std::min(pixels(*s, r.width), kMostSide), set.height = std::min(pixels(*s, r.height), kMostSide);
            lay(set);
        }
    }
    void take(const Become& b, Handles&) {
        auto* const s = at(b.surface);
        if (!s || s->popup || ((b.as == As::whole_screen || b.as == As::before_others) && !acts_.counts(b.act, now()))) return;
        become(*s, b.as);
    }
    void become(Surface& s, As as) {
        auto set = as_it_stands(s);
        constexpr std::uint32_t kNone = ~kAsks;
        switch (as) {
            case As::placed:        set.flags &= kNone; break;
            case As::maximised:     set.flags = (set.flags & kNone) | dis::maximised; break;
            case As::whole_screen:  set.flags = (set.flags & kNone) | dis::whole_screen; break;
            case As::put_away:      set.flags |= dis::put_away; break;
            case As::before_others: set.flags = (set.flags & ~dis::put_away) | dis::before_others; break;
        }
        if (s.out) s.stands = set.flags & kAsks;
        lay(set);
    }

    // What a person reads there: where a confined program runs first, which nothing the program says can push aside.
    // What a program says of itself, with the name of where it runs where a person is to know that.
    std::string named(const std::string& title) const { return manner_.confined.empty() ? title : std::format("[{}] {}", manner_.confined, title); }
    std::string titled(const Surface& s) const {
        std::string title = named(s.title);
        if (s.silent) title += " (it does not answer: close it again to end it)";
        return title;
    }
    display::Set as_it_stands(const Surface& s) const {
        const auto& l = s.limits;
        const auto  side = [&](std::uint32_t v) { return std::min(pixels(s, v), kMostSide); };
        return {.display = display_of(s.number), .title = titled(s), .flags = s.stands & kAsks,
                .least_width = side(l.least_width), .least_height = side(l.least_height), .most_width = side(l.most_width), .most_height = side(l.most_height)};
    }
    void dress(const Surface& s) {
        if (!s.popup) lay(as_it_stands(s));
    }

    void take(const Stay& stay, Handles&) {
        if (auto* const s = at(stay.surface)) {
            s->asked.reset();
            if (std::exchange(s->silent, false)) dress(*s);
        }
    }

    void take(const Areas& a, Handles&) {
        if (a.areas.size() % 5 != 0) throw Misfit{"the areas are not told in fives"};
        if (auto* const s = at(a.surface); s && !s->bordered) s->areas = a.areas, lay_areas(*s);
    }
    void lay_areas(const Surface& s) {
        display::Areas areas{display_of(s.number), s.areas};
        for (std::size_t i = 0; i < areas.areas.size(); ++i)
            if (i % 5 != 0) areas.areas[i] = place(s, areas.areas[i]);
        lay(areas);
    }
    void take(const Menu& m, Handles&) {
        const auto* const s = at(m.surface);
        if (s && !s->bordered && !s->popup && acts_.counts(m.act, now())) lay(display::Menu{display_of(m.surface), place(*s, m.x), place(*s, m.y)});
    }

    void take(const Cursor& c, Handles&) {
        display::Pointer p{.display = display_of(c.surface)};
        auto* const s = at(c.surface);
        std::optional<Picture> own;
        if (c.memory) {
            sized(c.width, c.height, opensal::kMostCursor);
            if (c.hot_x >= c.width || c.hot_y >= c.height) throw Misfit{"a pointer points within itself"};
            p.memory = picture(c.memory, c.offset, c.width * 4, c.width, c.height);
            p.offset = c.offset, p.width = c.width, p.height = c.height, p.hot_x = c.hot_x, p.hot_y = c.hot_y;
            if (s) own = kept(c.memory, c.offset, c.width, c.height, c.hot_x, c.hot_y);
        } else if (const auto name = opensal::cursor_named(c.name.empty() ? "none" : c.name); name != "none") p.name = name;
        if (!s || (c.memory && !parts_.states(part::picture))) return;
        s->pointer = std::move(own), s->cursor = c.memory ? "" : p.name.empty() ? "none" : p.name;
        lay(p);
    }

    void take(const Hold& h, Handles&) {
        auto* const s = at(h.surface);
        if (!s) return;
        const bool pointer = h.pointer && parts_.states(part::lock), keys = h.keys && parts_.states(part::grab);
        const bool more = (pointer && !(s->told.flags & is::pointer_held)) || (keys && !(s->told.flags & is::keys_held));
        if (more && (typed_to_ != h.surface || !acts_.counts(h.act, now()))) return;
        holds(*s, pointer, keys);
    }
    void holds(Surface& s, bool pointer, bool keys) {
        const auto held = (pointer ? is::pointer_held : 0) | (keys ? is::keys_held : 0);
        if ((s.told.flags & (is::pointer_held | is::keys_held)) == held) return;
        lay(display::Hold{display_of(s.number), pointer, keys});
        s.told.flags = (s.told.flags & ~(is::pointer_held | is::keys_held)) | held;
        say(s.told);
    }

    void take(const Typing& t, Handles&) {
        auto* const s = at(t.surface);
        if (!s || !parts_.states(part::text)) return;
        s->typing = t;
        if (!t.wanted) s->composes = false;
        lay_typing(*s);
    }
    void lay_typing(const Surface& s) {
        const auto& t = s.typing;
        lay(display::Typing{display_of(s.number), t.wanted, place(s, t.x), place(s, t.y), pixels(s, t.width), pixels(s, t.height), static_cast<display::Purpose>(t.purpose)});
    }

    // ── what passes between programs ────────────────────────────────

    void take(const Offer& o, Handles&) {
        if (o.place != Place::clipboard) throw Misfit{"a program offers for the clipboard alone"};
        if (!parts_.states(part::clipboard) || !acts_.counts(o.act, now())) return;
        mine_ = o;
        // A list of files is a list of names, and those of where a confined program runs lead elsewhere where it is read.
        if (!manner_.confined.empty()) std::erase(mine_.types, std::string(kFiles));
        lay(display::Offer{.place = display::Place::clipboard, .number = o.number, .types = mine_.types});
    }
    void take(const Ask& a, Handles&) {
        const auto has = [&](const There& there) { return there.number == a.number && std::ranges::contains(there.types, a.type); };
        const bool copied = parts_.states(part::clipboard) && has(clipboard_);
        if (dropped_ && has(*dropped_)) return fetch(*dropped_, a.type);
        if (!copied || !acts_.counts(a.act, now())) return say(Give{a.number, a.type, false, 0});
        if (manner_.confined.empty() || acts_.pastes(a.act)) return fetch(clipboard_, a.type);
        // It pastes by a way of its own: the person is shown the button that does it.
        withdraw([](const Own& o) { return o.pastes; });
        const auto* const s = at(pointed_ ? pointed_ : typed_to_);
        if (!s) return say(Give{a.number, a.type, false, 0});
        asks_paste_ = a;
        show_own(*s, paste_button(scale_of(*s)), last_x_, last_y_, true);
    }
    void fetch(const There& there, const std::string& type) {
        awaited_.push_back({there.number, there.theirs, type});
        lay(display::Ask{there.theirs, type});
    }
    void take(const Give& g, Handles& handles) {
        const auto asked = std::ranges::find(asked_, std::pair{g.number, g.type});
        if (asked == asked_.end()) return;    // one that nobody waits for any more
        asked_.erase(asked);
        const bool there = g.there && (g.bytes == 0 || link::Shared::known(handles[0], g.bytes).has_value());
        lay(display::Give{g.number, g.type, there, there ? g.bytes : 0}, there ? std::span<const link::Held>(handles) : std::span<const link::Held>{});
    }
    void take(const Drag&, Handles&) {}    // the part is not stated: no provider of displays can yet
    // What a program says where a system asks a person: one line, and no longer than such a place has.
    static std::string one_line(std::string text) {
        constexpr std::size_t kMost = 200;
        for (auto& c : text) if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) c = ' ';
        if (text.size() > kMost) {
            auto end = kMost;
            while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) --end;    // whole characters
            text.resize(end);
        }
        return text;
    }
    bool asks(What what) const {
        if (!stage_) return false;
        const auto parts = stage_->parts();
        const bool place = what == What::directory || what == What::save;
        return std::ranges::contains(parts, display::part::pick) && (!place || (parts_.states(part::save) && !std::ranges::contains(parts, provider::kFar)));
    }
    // A person is asked by the system the displays are of, in its own chooser, one thing at a time for a window.
    void take(const Pick& p, Handles&) {
        if (p.number < kPicked) throw Misfit{"a pick has a number that is an offer's"};
        if (!parts_.states(part::pick)) return;
        const bool asked = std::ranges::contains(picked_, p.surface, &Picked::surface);
        if (!at(p.surface) || asked || !acts_.counts(p.act, now()) || !asks(p.what)) return say(Files{p.number, {}, false});
        picked_.push_back({p.number, p.surface, kPicked + ++last_pick_});
        lay(display::Pick{.number = picked_.back().theirs, .display = display_of(p.surface), .what = static_cast<display::What>(p.what),
                          .title = named(one_line(p.title)), .name = one_line(p.name.substr(p.name.find_last_of("/\\") + 1)), .endings = p.endings});
    }

    template <class M> void take(const M&, Handles&) { throw Misfit{std::format("a program says no message {}", M::kNumber)}; }

    // ── what the displays say ───────────────────────────────────────

    void on(const display::Display& d, Handles&) {
        if (const auto own = own_.find(d.display - display::kAskedFor); own != own_.end()) return draw(own->first, own->second);
        auto* const s = upon(d.display);
        if (!s) return;
        const auto mode = display::Mode::of(d.mode);
        const bool first = !s->there(), denser = !first && s->on.density != d.density, comes = std::exchange(s->out, false) && !first;
        const bool other = first || s->told.wide != mode.width || s->told.high != mode.height || s->told.density != d.density || (comes && !s->last);
        s->on = d;
        if (comes) settles(*s);
        if (comes && !other && s->last) show(*s, {});
        if (!other && s->told.refresh == mode.refresh) return;
        s->told.surface = s->number, s->told.density = d.density, s->told.refresh = mode.refresh;
        if (other) ++s->told.size;
        s->told.wide = mode.width, s->told.high = mode.height;
        s->told.width = opensal::logical_of(mode.width, d.density), s->told.height = opensal::logical_of(mode.height, d.density);
        if (first) s->told.flags = s->bordered ? is::bordered : 0;
        if (denser && !comes) dress(*s);
        if (denser && !comes && !s->areas.empty()) lay_areas(*s);
        say(s->told);
        if (other) lets_go_of_last(*s);
    }

    void on(const display::State& state, Handles&) {
        auto* const s = upon(state.display);
        if (!s) return;
        s->room = state;
        const auto before = std::exchange(s->stands, state.flags);
        constexpr auto kSame = dis::typed_to | dis::seen | dis::maximised | dis::whole_screen | dis::put_away;
        const auto number = s->number;
        if (state.flags & dis::typed_to) typed_to_ = number;
        else if (typed_to_ == number) typed_to_ = 0;
        auto flags = (s->told.flags & ~kSame) | (state.flags & kSame);
        if (!(state.flags & dis::typed_to) && flags & (is::pointer_held | is::keys_held)) {    // nothing is held for who is not typed to
            lay(display::Hold{state.display, false, false});
            flags &= ~(is::pointer_held | is::keys_held);
        }
        if (std::exchange(s->told.flags, flags) != flags && s->there()) say(s->told);
        if (state.flags & ~before & dis::typed_to) offer_clipboard();
        if (!(state.flags & (dis::maximised | dis::whole_screen)) && s->there()) s->width = s->told.width, s->height = s->told.height;
        if (!(state.flags & dis::whole_screen)) s->named = false;
        else if (!std::exchange(s->named, true) && !manner_.confined.empty()) {
            auto       sign = words(std::format("{}   {}", manner_.confined, kLetsGo), scale_of(*s));
            const auto x = (static_cast<double>(s->told.wide) - sign.width) / 2 * opensal::kDensity / s->on.density;
            show_own(*s, std::move(sign), std::max(0., x), 16, false);
        }
    }

    void on(const Gone& g, Handles&) {
        devices_.erase(g.number);
        if (g.number < display::kAskedFor) return;
        const auto number = g.number - display::kAskedFor;
        if (const auto own = own_.find(number); own != own_.end()) {
            if (own->second.memory_number) lay(provider::Forget{own->second.memory_number});
            const bool pasted = own->second.pastes;
            own_.erase(own);
            if (pasted) no_paste();
            return;
        }
        if (const auto l = leaving_.find(g.number); l != leaving_.end()) {
            if (--l->second == 0) leaving_.erase(l);
        } else if (at(number)) goes(number, g.reason.empty() ? "its display has gone" : g.reason, true);
    }

    void on(const display::Shown& shown, Handles&) {
        auto* const s = upon(shown.display);
        if (!s) return;
        s->laid = false;
        if (!std::exchange(s->again, false)) {
            if (std::exchange(s->waits, false)) say(Shown{s->number, shown.number, shown.when});
        } else if (s->waits && s->last) show(*s, s->last->changed);
    }

    void on(const display::Asked& asked, Handles&) {
        if (auto* const s = upon(asked.display)) closes(*s);
    }
    void closes(Surface& s) {
        if (s.silent) return void(over(Ended::person, "it did not answer, and the person ended it"));
        if (s.asked) return;
        s.asked = now();
        say(Asked{s.number});
    }

    void on(const display::Text& t, Handles&) {
        auto* const s = upon(t.display);
        if (s && s->typing.wanted) s->composes = !t.typed && !t.text.empty(), say(Text{s->number, t.typed, t.text, t.begin, t.end});
    }
    void on(const input::Layout& layout, Handles&) { keyboard_.hear(layout); }
    void on(const display::Looks& looks, Handles&) { say(Looks{static_cast<Known>(looks.dark), static_cast<Known>(looks.still), 0}); }

    void on(const display::Offer& o, Handles&) {
        if (o.place == display::Place::clipboard) {
            clipboard_ = {++last_there_, o.number, o.types};
            return offer_clipboard();
        }
        const auto* const s = upon(o.display);
        if (!s || !parts_.states(part::drop)) return;
        // One number for as long as it is dragged.
        const There there{over_ && over_->theirs == o.number ? over_->number : ++last_there_, o.number, o.types};
        over_ = there, over_on_ = s->number;
        if (o.dropped) dropped_ = there;
        if (o.dropped || o.types.empty()) over_.reset();
        say(Offer{.place = Place::over, .number = there.number, .surface = s->number, .x = fine(*s, o.x), .y = fine(*s, o.y), .dropped = o.dropped, .types = o.types});
    }
    // To a program that is typed to, once for each it has not been told of.
    void offer_clipboard() {
        if (!typed_to_ || !parts_.states(part::clipboard) || told_of_ == clipboard_.number) return;
        told_of_ = clipboard_.number;
        say(Offer{.place = Place::clipboard, .number = clipboard_.number, .types = clipboard_.types});
    }
    void on(const display::Ask& a, Handles&) {
        if (mine_.number != a.number || !std::ranges::contains(mine_.types, a.type)) return lay(display::Give{a.number, a.type, false, 0});
        asked_.emplace_back(a.number, a.type);
        say(Ask{a.number, a.type, 0});
    }
    // Whose question an answer is of; none where nobody asked it. `more`: it is not all of the answer.
    std::optional<std::uint64_t> answers(std::uint64_t theirs, std::string_view type, bool more = false) {
        const auto awaited = std::ranges::find_if(awaited_, [&](const Awaited& a) { return a.theirs == theirs && a.type == type; });
        if (awaited == awaited_.end()) return std::nullopt;
        const auto number = awaited->number;
        if (!more) awaited_.erase(awaited);
        return number;
    }
    void on(const display::Give& g, Handles& handles) {
        if (const auto number = answers(g.number, g.type)) say(Give{*number, g.type, g.there, g.bytes}, handles);
    }
    void on(const display::Files& f, Handles& handles) {
        if (const auto picked = std::ranges::find(picked_, f.number, &Picked::theirs); picked != picked_.end()) {
            const auto number = picked->number;
            if (!f.more) picked_.erase(picked);
            return say(Files{number, f.names, f.more}, handles);
        }
        if (const auto number = answers(f.number, kFiles, f.more)) say(Files{*number, f.names, f.more}, handles);
    }

    template <class M> void on(const M&, Handles&) {}    // of what no surface is about
    void on(const provider::Ended& e, Handles&) { lost_ = std::format("the displays are gone: {}", e.reason); }

    // ── what a person does ──────────────────────────────────────────

    void on(const input::Capabilities& c, Handles&) {
        auto& d = devices_[c.device];
        d.can = c;
        if (c.kinds & input::kind::pointer) {
            const auto* const s = upon(c.display);
            pointed_ = s ? s->number : 0;
        }
    }
    void on(const input::Report& r, Handles&) {
        const auto found = devices_.find(r.device);
        if (found == devices_.end()) return;
        auto& d = found->second;
        std::vector<Event> events;
        for (const auto packed : r.events) events.push_back(Event::of(packed));
        if (d.can.kinds & input::kind::keyboard) typed(events, r.when);
        if (d.can.kinds & input::kind::pointer) pointed(d, events, r.when);
        if (d.can.kinds & input::kind::touch) touched(d, events, r.when);
        if (d.can.kinds & input::kind::pen) penned(d, events, r.when);
    }

    void typed(std::span<const Event> events, std::uint64_t when) {
        for (const auto& e : events) {
            if (e.type != ev::key || (e.code >= 0x100 && e.code < 0x160)) continue;    // a button's
            const auto [symbol, held] = keyboard_.strikes(e.code, e.value);
            auto* const s = at(typed_to_);
            if (e.value == 1 && symbol == keys::sym::escape && (held & (opensal::mod::ctrl | opensal::mod::alt)) == (opensal::mod::ctrl | opensal::mod::alt) && s && lets_go(*s)) {
                swallowed_ = e.code;
                continue;
            }
            if (swallowed_ == e.code) {
                if (e.value == 0) swallowed_ = 0;
                continue;
            }
            if (!s) continue;
            const auto act = e.value == 2 ? 0 : acts_.given(s->number, e.code, e.value == 1, keys::pastes(symbol, held), now());
            if (e.value) keys_down_[e.code] = s->number;
            else keys_down_.erase(e.code);
            say(Key{s->number, act, when, static_cast<Press>(std::clamp(e.value, 0, 2)), e.code, symbol, held});
            // Where there is no input method the keys write (opensal §3.9).
            if (const auto c = writes_ || !e.value || !s->typing.wanted ? U'\0' : keys::written(symbol, held)) say(Text{s->number, true, keys::utf8(c), 0, 0});
        }
    }
    // The provider's own combination: what is held is let go, and a window that has all of the screen gives it back.
    bool lets_go(Surface& s) {
        const bool held = (s.told.flags & (is::pointer_held | is::keys_held)) != 0, whole = (s.stands & dis::whole_screen) != 0;
        if (held) holds(s, false, false);
        if (whole) become(s, As::placed);
        return held || whole;
    }

    static std::uint32_t fine(const Surface& s, double device) { return opensal::fine(device * opensal::kDensity / s.on.density); }
    // Where a value from 0 to 32767 is upon a surface, in device pixels.
    static double across(std::int32_t v, std::uint32_t size) { return static_cast<double>(v) * (size - 1) / input::kAxisMost; }

    void pointed(Device& d, std::span<const Event> events, std::uint64_t when) {
        const auto on = d.can.display;
        const auto own = own_.find(on - display::kAskedFor);
        auto* const s = upon(on);
        bool  moved = false;
        std::int32_t right = 0, down = 0, wheel_right = 0, wheel_down = 0;
        for (const auto& e : events) {
            if (e.type == ev::abs && e.code == ev::abs_x) d.x = e.value, moved = true;
            else if (e.type == ev::abs && e.code == ev::abs_y) d.y = e.value, moved = true;
            else if (e.type == ev::rel && e.code == ev::rel_x) right += e.value;
            else if (e.type == ev::rel && e.code == ev::rel_y) down += e.value;
            else if (e.type == ev::rel && e.code == ev::rel_hwheel_hi) wheel_right += e.value;
            else if (e.type == ev::rel && e.code == ev::rel_wheel_hi) wheel_down -= e.value;    // up is away from the person there
        }
        if (own != own_.end()) {
            const bool pressed = std::ranges::any_of(events, [](const Event& e) { return e.type == ev::key && e.code == ev::left && e.value == 0; });
            if (!pressed || !own->second.pastes) return;
            if (const auto ask = std::exchange(asks_paste_, std::nullopt)) {
                if (ask->number == clipboard_.number) fetch(clipboard_, ask->type);
                else say(Give{ask->number, ask->type, false, 0});    // something else was copied meanwhile
            }
            return withdraw([](const Own& o) { return o.pastes; });
        }
        if (!s || !s->there()) return;
        const auto x = across(d.x, s->told.wide), y = across(d.y, s->told.high);
        const auto fx = fine(*s, x), fy = fine(*s, y), held = keyboard_.modifiers();
        const auto tell = [&](Does does, std::uint32_t button = 0, std::uint64_t act = 0) { say(Pointer{s->number, act, when, does, fx, fy, button, held}); };
        const auto arrive = [&] {
            if (std::exchange(d.arrives, false)) d.over = s->number, tell(Does::comes);
        };
        last_x_ = opensal::logical(fx), last_y_ = opensal::logical(fy);
        const bool arrives = d.arrives;
        if (moved) arrive();
        if (moved && !arrives) tell(Does::moves);
        for (const auto& e : events) {
            if (e.type != ev::key) continue;
            if (e.code == ev::here) {
                if (e.value) d.arrives = true;
                else if (!std::exchange(d.arrives, false)) d.over = 0, d.pressed.clear(), tell(Does::leaves);
            } else if (e.code >= ev::left && e.code <= ev::extra) {
                arrive();
                if (borders(*s, e.code, e.value != 0)) continue;
                const auto act = acts_.given(s->number, e.code, e.value != 0, false, now());
                if (e.value) d.pressed.insert(e.code);
                else d.pressed.erase(e.code);
                tell(e.value ? Does::presses : Does::lets_go, e.code, act);
            }
        }
        if (right || down) say(Moved{s->number, when, fine(*s, right), fine(*s, down)});
        if (wheel_right || wheel_down) arrive(), say(Wheel{s->number, when, fx, fy, static_cast<std::uint32_t>(wheel_right), static_cast<std::uint32_t>(wheel_down), held});
    }
    // A button upon one of the buttons that are part of a border the program drew: it is this side's to do (opensal §4.2).
    bool borders(Surface& s, std::uint32_t button, bool down) {
        if (button != ev::left) return false;
        std::optional<std::uint32_t> in;
        for (std::size_t i = 0; i + 5 <= s.areas.size() && !in; i += 5) {
            const auto n = [&](std::size_t k) { return static_cast<double>(static_cast<std::int32_t>(s.areas[i + k])); };
            if (last_x_ >= n(1) && last_y_ >= n(2) && last_x_ < n(1) + n(3) && last_y_ < n(2) + n(4)) in = s.areas[i];
        }
        if (down) {
            s.pressed = in && *in >= display::area::put_away ? in : std::nullopt;
            return s.pressed.has_value();
        }
        const auto pressed = std::exchange(s.pressed, std::nullopt);
        if (!pressed) return false;
        if (pressed != in) return true;
        if (*in == display::area::put_away) become(s, As::put_away);
        else if (*in == display::area::maximise) become(s, s.stands & dis::maximised ? As::placed : As::maximised);
        else closes(s);
        return true;
    }

    std::uint32_t pressure(const Device& d, std::uint16_t code, std::int32_t value) const {
        for (std::size_t i = 0; i + 3 <= d.can.axes.size(); i += 3) {
            const auto least = static_cast<std::int32_t>(d.can.axes[i + 1]), most = static_cast<std::int32_t>(d.can.axes[i + 2]);
            if (d.can.axes[i] == code && most > least) return static_cast<std::uint32_t>(std::clamp((static_cast<double>(value) - least) / (static_cast<double>(most) - least), 0., 1.) * 65535);
        }
        return 0;
    }
    void touched(Device& d, std::span<const Event> events, std::uint64_t when) {
        auto* const s = upon(d.can.display);
        for (const auto& e : events) {
            if (e.type != ev::abs) continue;
            if (e.code == ev::abs_slot) d.slot = e.value;
            auto& f = d.fingers[d.slot];
            if (e.code == ev::abs_tracking) f.id = e.value, f.changed = true;
            else if (e.code == ev::abs_touch_x) f.x = e.value, f.changed = true;
            else if (e.code == ev::abs_touch_y) f.y = e.value, f.changed = true;
            else if (e.code == ev::abs_touch_pressure) f.pressure = e.value, f.changed = true;
        }
        for (auto& [slot, f] : d.fingers) {
            if (!std::exchange(f.changed, false)) continue;
            const bool down = f.id >= 0;
            const auto does = down ? std::exchange(f.begun, true) ? Does::moves : Does::presses : Does::lets_go;
            if (!down && !std::exchange(f.begun, false)) continue;
            if (!s || !s->there()) continue;
            const auto finger = static_cast<std::uint32_t>(slot);
            const auto x = fine(*s, across(f.x, s->told.wide)), y = fine(*s, across(f.y, s->told.high));
            const auto act = does == Does::moves ? 0 : acts_.given(s->number, 0x1'0000'0000ull | finger, down, false, now());
            if (parts_.states(part::touch)) say(Touch{s->number, act, when, does, finger, x, y, pressure(d, ev::abs_touch_pressure, f.pressure)});
            else if (slot == 0) as_pointer(*s, act, when, does, x, y);
        }
    }
    // A finger or a pen for a program that knows of a pointer alone.
    void as_pointer(const Surface& s, std::uint64_t act, std::uint64_t when, Does does, std::uint32_t x, std::uint32_t y) {
        if (does == Does::presses) say(Pointer{s.number, 0, when, Does::comes, x, y, 0, keyboard_.modifiers()});
        say(Pointer{s.number, act, when, does, x, y, does == Does::moves ? 0u : ev::left, keyboard_.modifiers()});
        if (does == Does::lets_go) say(Pointer{s.number, 0, when, Does::leaves, x, y, 0, keyboard_.modifiers()});
    }
    void penned(Device& d, std::span<const Event> events, std::uint64_t when) {
        auto* const s = upon(d.can.display);
        const auto  before = d.pen;
        const bool  was = d.near;
        for (const auto& e : events) {
            const auto flag = [&](std::uint32_t of) { d.pen = e.value ? d.pen | of : d.pen & ~of; };
            if (e.type == ev::abs && e.code == ev::abs_x) d.x = e.value;
            else if (e.type == ev::abs && e.code == ev::abs_y) d.y = e.value;
            else if (e.type == ev::abs && e.code == ev::abs_pressure) d.pressure = e.value;
            else if (e.type == ev::abs && e.code == ev::abs_tilt_x) d.tilt_x = e.value;
            else if (e.type == ev::abs && e.code == ev::abs_tilt_y) d.tilt_y = e.value;
            else if (e.type != ev::key) continue;
            else if (e.code == ev::pen) d.near = e.value != 0;
            else if (e.code == ev::eraser) d.near = e.value != 0, flag(pen::eraser);
            else if (e.code == ev::touch) flag(pen::touches);
            else if (e.code == ev::stylus) flag(pen::button);
            else if (e.code == ev::stylus2) flag(pen::second);
        }
        if (!s || !s->there()) return;
        const auto x = fine(*s, across(d.x, s->told.wide)), y = fine(*s, across(d.y, s->told.high));
        const bool tip = d.pen & pen::touches, had = before & pen::touches;
        const auto tell = [&](Does does) {
            const auto act = does == Does::presses || does == Does::lets_go ? acts_.given(s->number, 0x2'0000'0000ull, does == Does::presses, false, now()) : 0;
            if (parts_.states(part::pen))
                say(Pen{s->number, act, when, does, x, y, pressure(d, ev::abs_pressure, d.pressure), static_cast<std::uint32_t>(d.tilt_x), static_cast<std::uint32_t>(d.tilt_y), d.pen});
            else if (does != Does::comes && does != Does::leaves && (tip || had)) as_pointer(*s, act, when, does, x, y);
        };
        if (d.near && !was) tell(Does::comes);
        if (tip != had) tell(tip ? Does::presses : Does::lets_go);
        else if (d.near && was) tell(Does::moves);
        if (!d.near && was) tell(Does::leaves);
    }

    // ── signs of this side's own ────────────────────────────────────

    static std::uint32_t scale_of(const Surface& s) { return std::max(1u, (s.on.density + opensal::kDensity / 2) / opensal::kDensity) * 2; }
    void show_own(const Surface& s, Sign sign, double x, double y, bool pastes) {
        const auto whole = [](double v) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(v)); };
        const auto number = ++last_own_;
        lay(display::Open{.display = display_of(number), .width = opensal::logical_of(sign.width, s.on.density), .height = opensal::logical_of(sign.height, s.on.density), .framed = false,
                          .as = pastes ? display::As::list : display::As::tip, .of = display_of(s.number), .x = place(s, whole(x)), .y = place(s, whole(y))});
        own_.emplace(number, Own{.of = s.number, .pastes = pastes, .sign = std::move(sign), .until = now() + (pastes ? kAsksPaste : kNamed)});
    }
    void draw(std::uint32_t number, Own& own) {
        if (own.memory) return;
        const auto unit = std::max(stage_->memory_unit(), link::Shared::unit());
        const auto pixels = std::as_bytes(std::span(own.sign.pixels));
        auto memory = link::Shared::make((pixels.size() + unit - 1) / unit * unit);
        if (!memory) return;
        own.memory = *std::move(memory);
        std::ranges::copy(pixels, own.memory->bytes().begin());
        own.memory_number = ++last_memory_;
        lay(provider::Memory{own.memory_number, own.memory->bytes().size()}, std::span(&own.memory->file(), 1));
        lay(display::Frame{display_of(number), 1, own.memory_number, 0, own.sign.width * 4, own.sign.width, own.sign.height, {}});
    }
    void withdraw(const std::function<bool(const Own&)>& which) {
        bool pasted = false;
        std::erase_if(own_, [&](const auto& each) {
            const auto& [number, own] = each;
            if (!which(own)) return false;
            lay(display::Shut{display_of(number)});
            ++leaving_[display_of(number)];
            if (own.memory_number) lay(provider::Forget{own.memory_number});
            pasted |= own.pastes;
            return true;
        });
        if (pasted) no_paste();
    }
    // The person did not say yes.
    void no_paste() {
        if (const auto ask = std::exchange(asks_paste_, std::nullopt)) say(Give{ask->number, ask->type, false, 0});
    }

    std::shared_ptr<Bell>                  bell_;
    std::shared_ptr<link::End>             end_;
    Manner                                 manner_;
    std::string                            why_;
    link::Parts                            parts_ { {}, {} };
    std::map<std::uint32_t, Surface>       surfaces_;
    std::map<std::uint32_t, int>           leaving_;                 // displays that were shut, or went with one, and have not said that they are gone
    link::Memories                         memories_;
    std::map<std::uint32_t, std::uint32_t> memory_numbers_;          // as the displays know them
    std::uint32_t                          last_memory_ { 0 }, last_own_ { opensal::kMostNumber }, typed_to_ { 0 }, pointed_ { 0 }, swallowed_ { 0 };
    double                                 last_x_ { 0 }, last_y_ { 0 };    // where the pointer was last, logical
    std::map<std::uint32_t, Device>        devices_;
    keys::Keyboard                         keyboard_;
    Acts                                   acts_;
    Offer                                  mine_;                    // what the program has put on the clipboard
    There                                  clipboard_;               // and what lies there of others
    std::uint64_t                          told_of_ { 0 }, last_there_ { 0 };
    std::optional<There>                   over_, dropped_;          // what a person drags over a surface, and what they let go there
    std::uint32_t                          over_on_ { 0 };
    std::vector<Awaited>                   awaited_;
    std::vector<std::pair<std::uint64_t, std::string>> asked_;       // of the program, and not given yet
    std::optional<Ask>                     asks_paste_;
    std::vector<Picked>                    picked_;                  // what a person is asked to choose, and has not yet
    std::uint64_t                          last_pick_ { 0 };
    std::string                            protocol_;                // what the program speaks, and of which node each surface is the picture
    std::map<std::uint32_t, std::string>   spoken_;
    std::uint64_t                          last_reader_ { 0 };
    std::map<std::uint32_t, Own>           own_;
    std::map<std::uint32_t, std::uint32_t> keys_down_;               // and the surface that each was told to
    bool                                   writes_ { true };         // the displays have an input method
    std::optional<std::string>             lost_;                    // why there are no displays any more
    std::optional<Ended>                   ended_;
    std::unique_ptr<Stage>                 stage_;                   // its threads, and the next one's, are gone before the rest
    link::Inbox                            inbox_;
};

}  // namespace

Ended serve(std::shared_ptr<link::End> program, const Raise& raise, const Manner& manner) { return Conversation{std::move(program), raise, manner}.run(); }

}  // namespace osal
