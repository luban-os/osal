// osal.desk: a program and a person at the displays of memory, with osal's rules between them: the harness of opensal's checks. With
// `Manner::showing` there are two such places, and the person goes with the program from one to the other.
export module osal.desk;

import std;
export import opensal.conformance.surface;
export import osal.between;
export import osal.headless;
export import osal.far.away;
export import osal.far.relay;
export import osal.server;

export namespace osal {

class Desk {
public:
    Desk();
    explicit Desk(Manner manner);
    Desk(Manner manner, Headless::Options options);
    Desk(Manner manner, Headless::Options options, Headless::Options other);
    // The person is at another device, beyond this network: what is seen there comes by `far::away` and `far::Relay`.
    Desk(Manner manner, Headless::Options options, Network network);
    ~Desk();

    // openhal's harness of a provider's user.
    std::span<std::byte> memory(std::uint64_t bytes);
    void send(const surface::Message& message);
    std::optional<surface::Message> receive();
    std::optional<surface::Message> receive(std::chrono::nanoseconds most);
    // And opensal's, of a person.
    std::vector<std::string> contents() const;
    std::vector<link::Held>  takes();                                           // the handles that came with the last message
    void gives(std::uint64_t number, const std::string& type, const std::string& what);
    bool types(std::uint32_t surface, std::uint32_t code, bool down);
    bool points(std::uint32_t surface, double x, double y);
    bool presses(std::uint32_t surface, std::uint32_t button, bool down);
    bool turns(std::uint32_t surface, std::int32_t down);
    bool writes(std::uint32_t surface, const std::string& text, bool typed);
    bool resizes(std::uint32_t surface, std::uint32_t wide, std::uint32_t high);
    bool closes(std::uint32_t surface);
    bool shortens();                                                            // the file of the memory that was asked for last
    bool looks_at(std::uint32_t surface);
    bool copies(const std::string& type, const std::string& what);
    std::optional<std::string> pastes(const std::string& type);
    bool drops(std::uint32_t surface, double x, double y, const std::string& name, const std::string& what);
    // One who chooses files where the system asks them to.
    void chooses(const std::vector<std::pair<std::string, std::string>>& files);
    void ponders(bool on);
    std::size_t was_asked() const;
    std::string was_offered() const;
    std::string was_told() const;                                               // the title of what they chose in
    bool writes_chosen(const std::string& words);
    std::string chosen_holds() const;
    std::optional<opensal::conformance::Sight> sees(std::uint32_t surface);

    // One who reads the program's subject (Manner::readers), and what passes between the two.
    bool reads(const std::string& who, surface::May most);
    bool passes(const std::string& words);
    void ends_reading();

    // The program is shown at the other place (Manner::showing), or at none.
    bool goes(bool shown);

    // How the conversation ended, once it has.
    std::optional<Ended> ended(std::chrono::seconds most = std::chrono::seconds{10});

    Headless& person();                                                         // where the program is shown, or was last
    // Of one beyond a network: it breaks, and another takes its place; and what of it has passed.
    void breaks();
    bool mends();
    int  told() const;                                                          // how often whoever has the relay was told that it broke
    std::optional<far::Relay::Ended> relayed(std::chrono::seconds most = std::chrono::seconds{10});
    // When each picture came to the screen there, since this was asked last.
    std::vector<std::chrono::steady_clock::time_point> came();

private:
    void begins(Manner manner);
    void arrives();
    struct State;
    std::unique_ptr<State> s_;
};

}  // namespace osal

module :private;

import mcpplibs.mtest;
import openkal.fs;
import openkal.types;

namespace osal {

namespace ev = openhal::input::ev;

struct Desk::State {
    std::array<Headless, 2>                    places;
    std::size_t                                at { 0 };
    State(Headless::Options options, Headless::Options other) : places{Headless{options}, Headless{other}} {}
    std::shared_ptr<link::End>                 program;
    std::unique_ptr<link::Inbox>               inbox;
    std::vector<std::shared_ptr<link::Shared>> made;
    std::vector<link::Held>                    came;
    std::filesystem::path                      files;
    std::filesystem::path in_files(const std::string& name) {
        if (files.empty()) {
            static std::atomic<int> made{0};
            files = std::filesystem::temp_directory_path() / std::format("osal-desk-{}-{}", std::chrono::steady_clock::now().time_since_epoch().count(), ++made);
            std::filesystem::create_directories(files);
        }
        return files / name;
    }
    struct Chooser {
        std::mutex                         mutex;
        std::condition_variable            decides;
        bool                               ponders { false };
        std::size_t                        asked { 0 };
        std::string                        offered, title;
        std::vector<std::filesystem::path> files;
    };
    std::shared_ptr<Chooser>                   chooser { std::make_shared<Chooser>() };
    std::future<Ended>                         serves;
    std::shared_ptr<Readers>                   readers;
    std::shared_ptr<Showing>                   showing;
    std::shared_ptr<link::End>                 reader, read;                    // the one who reads; the program's end of it

    // Beyond a network: whoever shows windows there, and the relay that is their program.
    std::optional<Network>                     network;
    std::unique_ptr<far::Relay>                relay;
    std::shared_ptr<far::Way>                  way;                             // this side's end
    std::future<Ended>                         there;
    std::future<far::Relay::Ended>             relays;
    std::atomic<int>                           told { 0 };

    // The displays there, of which it is known when a picture comes; and which show as many as the network's screen does.
    struct Screen { std::mutex mutex; std::vector<std::chrono::steady_clock::time_point> came; };
    std::shared_ptr<Screen>                    screen { std::make_shared<Screen>() };
    class Watched final : public Stage {
    public:
        Watched(std::unique_ptr<Stage> to, std::shared_ptr<Screen> screen, std::uint32_t refresh) : to_{std::move(to)}, screen_{std::move(screen)}, refresh_{refresh} {}
        std::vector<std::string> parts() const override { return to_->parts(); }
        std::uint64_t memory_unit() const override { return to_->memory_unit(); }
        bool say(const display::Message& message, std::span<const link::Held> handles) override {
            if (std::holds_alternative<display::Frame>(message)) {
                const std::lock_guard held{screen_->mutex};
                screen_->came.push_back(std::chrono::steady_clock::now());
            }
            return to_->say(message, handles);
        }
        std::optional<display::Message> hear(std::vector<link::Held>& handles) override {
            auto m = to_->hear(handles);
            if (auto* d = m ? std::get_if<display::Display>(&*m) : nullptr; d && refresh_) {
                auto mode = display::Mode::of(d->mode);
                mode.refresh = refresh_, d->mode = mode.packed(), d->modes = {d->mode};
            }
            return m;
        }
        bool over() const override { return to_->over(); }

    private:
        std::unique_ptr<Stage>  to_;
        std::shared_ptr<Screen> screen_;
        std::uint32_t           refresh_;
    };
    Raise watched(Raise to) {
        return [to = std::move(to), screen = screen, refresh = network->refresh](std::function<void()> woken) {
            return to(std::move(woken)).transform([&](std::unique_ptr<Stage> s) -> std::unique_ptr<Stage> { return std::make_unique<Watched>(std::move(s), screen, refresh); });
        };
    }

    Raise stage(std::size_t which) {
        if (!network) return places[which].stage();
        return [this, which](std::function<void()> woken) -> std::expected<std::unique_ptr<Stage>, std::string> {
            if (!relay) {
                auto ends = link::End::pair();
                if (!ends) return std::unexpected(ends.error());
                there = std::async(std::launch::async, [first = watched(places[which].stage()), end = std::move(ends->second)]() mutable { return serve(std::move(end), first); });
                auto met = far::Relay::upon({std::move(ends->first), nullptr}, {.broken = [this] { ++told; }});
                if (!met) return std::unexpected(met.error());
                relay = *std::move(met);
                relays = std::async(std::launch::async, [r = relay.get()] { return r->run(); });
            }
            auto ways = between(*network);
            relay->take(ways.second);
            way = ways.first;
            return far::away(ways.first)(std::move(woken));
        };
    }
};

Desk::Desk() : Desk{Manner{}, Headless::Options{}} {}
Desk::Desk(Manner manner) : Desk{std::move(manner), Headless::Options{}} {}
Desk::Desk(Manner manner, Headless::Options options) : Desk{std::move(manner), options, options} {}
Desk::Desk(Manner manner, Headless::Options options, Headless::Options other) : s_{std::make_unique<State>(options, other)} { begins(std::move(manner)); }
Desk::Desk(Manner manner, Headless::Options options, Network network) : s_{std::make_unique<State>(options, options)} {
    s_->network = network;
    s_->network->passes = std::make_shared<std::atomic<std::chrono::steady_clock::time_point>>(std::chrono::steady_clock::now());
    begins(std::move(manner));
}
void Desk::begins(Manner manner) {
    using namespace mcpplibs::mtest;
    s_->readers = manner.readers, s_->showing = manner.showing;
    auto ends = link::End::pair();
    expect(fatal(ends.has_value()));
    s_->serves = std::async(std::launch::async, [first = s_->stage(0), end = std::move(ends->second), manner]() mutable { return serve(std::move(end), first, manner); });
    s_->program = std::move(ends->first);
    s_->inbox = std::make_unique<link::Inbox>(s_->program);
}

void Desk::breaks() {
    if (s_->way) s_->way->shut();
}
int  Desk::told() const { return s_->told; }
bool Desk::mends() { return s_->showing && s_->showing->upon(s_->stage(0)).has_value(); }
std::vector<std::chrono::steady_clock::time_point> Desk::came() {
    const std::lock_guard held{s_->screen->mutex};
    return std::exchange(s_->screen->came, {});
}
std::optional<far::Relay::Ended> Desk::relayed(std::chrono::seconds most) {
    if (!s_->relays.valid() || s_->relays.wait_for(most) != std::future_status::ready) return std::nullopt;
    return s_->relays.get();
}
// `shown` comes before they see it there: what was drawn is on its way, and is shown sixty times a second.
void Desk::arrives() {
    if (!s_->network) return;
    // Nothing more passes: the picture came, and it was said back that it is seen. However long a computer with much to do takes for it.
    const auto rests = s_->network->each_way * 2 + std::chrono::milliseconds{60};
    const auto from  = std::chrono::steady_clock::now();
    for (auto now = from; now < from + std::chrono::seconds{3} && now < std::max(from, s_->network->passes->load()) + rests; now = std::chrono::steady_clock::now()) std::this_thread::sleep_for(std::chrono::milliseconds{5});
}
Headless& Desk::person() { return s_->places[s_->at]; }
bool Desk::goes(bool shown) {
    if (!s_->showing) return false;
    if (!shown) return s_->showing->upon_none(), true;
    const auto other = 1 - s_->at;
    if (!s_->showing->upon(s_->places[other].stage())) return false;
    return s_->at = other, true;
}
std::optional<surface::Message> Desk::receive() { return receive(std::chrono::seconds{10}); }
bool Desk::types(std::uint32_t surface, std::uint32_t code, bool down) { return person().keys(surface, code, down); }
bool Desk::points(std::uint32_t surface, double x, double y) { return person().points(surface, x, y); }
bool Desk::presses(std::uint32_t surface, std::uint32_t button, bool down) { return person().presses(surface, button, down); }
bool Desk::writes(std::uint32_t surface, const std::string& text, bool typed) { return person().displays().writes(display_of(surface), text, typed), true; }
bool Desk::resizes(std::uint32_t surface, std::uint32_t wide, std::uint32_t high) { return arrives(), person().displays().resizes(display_of(surface), wide, high), true; }
bool Desk::closes(std::uint32_t surface) { return person().closes(surface); }
bool Desk::looks_at(std::uint32_t surface) { return person().displays().looks_at(surface ? display_of(surface) : 0), true; }

Desk::~Desk() {
    s_->inbox.reset();
    s_->program.reset();
    if (s_->serves.valid()) s_->serves.wait();
    if (s_->relay) s_->relay->end();
    if (s_->relays.valid()) s_->relays.wait();
    s_->relay.reset();    // and whoever showed windows to it ends
    std::error_code ignored;
    if (!s_->files.empty()) std::filesystem::remove_all(s_->files, ignored);
}

std::span<std::byte> Desk::memory(std::uint64_t bytes) {
    auto shared = link::Shared::make(bytes);
    return shared ? s_->made.emplace_back(*std::move(shared))->bytes() : std::span<std::byte>{};
}

bool Desk::reads(const std::string& who, surface::May most) {
    if (!s_->readers) return false;
    // What the program said a moment ago may be on its way.
    std::expected<std::shared_ptr<link::End>, std::string> met = std::unexpected(std::string{});
    for (int tries = 0; tries < 20 && !met; ++tries) {
        met = s_->readers->bring(who, most);
        if (!met) std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    if (met) s_->reader = *std::move(met), s_->read.reset();
    return met.has_value();
}
bool Desk::passes(const std::string& words) {
    if (!s_->read && !s_->came.empty()) s_->read = std::make_shared<link::End>(s_->came.front().release().h), s_->came.clear();
    if (!s_->read || !s_->reader) return false;
    const auto one_way = [&](link::End& from, link::End& to) {
        if (!from.send(std::as_bytes(std::span(words)))) return false;
        const auto came = to.receive();
        return came && std::ranges::equal(came->bytes, std::as_bytes(std::span(words)));
    };
    return one_way(*s_->read, *s_->reader) && one_way(*s_->reader, *s_->read);
}
void Desk::ends_reading() { s_->reader.reset(); }

bool Desk::shortens() { return !s_->made.empty() && kal_fs_truncate(kal_file{s_->made.back()->file().file()}, 0) == kal_ok; }

void Desk::send(const surface::Message& message) {
    const bool file = provider::handles_of(message) == 1 && !s_->made.empty();
    s_->program->send(surface::encode(message), file ? std::span(&s_->made.back()->file(), 1) : std::span<const link::Held>{});
}

std::optional<surface::Message> Desk::receive(std::chrono::nanoseconds most) {
    auto received = s_->inbox->wait(most);
    if (!received) return std::nullopt;
    auto message = surface::decode(received->bytes);
    if (!message) return std::nullopt;
    s_->came = std::move(received->handles);
    return *std::move(message);
}

std::vector<link::Held> Desk::takes() { return std::exchange(s_->came, {}); }

std::vector<std::string> Desk::contents() const {
    std::vector<std::string> all;
    for (const auto& held : s_->came) {
        kal_node_info info{};
        info.self_size = sizeof info;
        const bool sized = kal_fs_file_info(kal_file{held.file()}, kal::fs::field::size, &info) == kal_ok;
        const auto mapped = sized && info.size ? link::Shared::map(held, info.size, false) : std::unexpected(std::string{});
        const auto bytes = mapped ? (*mapped)->bytes() : std::span<std::byte>{};
        all.emplace_back(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }
    return all;
}

void Desk::gives(std::uint64_t number, const std::string& type, const std::string& what) {
    const auto bytes = memory(link::Shared::unit());
    std::ranges::copy(std::as_bytes(std::span(what)), bytes.begin());
    send(surface::Give{number, type, true, what.size()});
}

bool Desk::turns(std::uint32_t surface, std::int32_t down) {
    person().displays().presses(display_of(surface), {{ev::rel, ev::rel_wheel_hi, -down}});
    return true;
}
bool Desk::copies(const std::string& type, const std::string& what) {
    const auto bytes = std::as_bytes(std::span(what));
    person().displays().copies(type, {bytes.begin(), bytes.end()});
    return true;
}
std::optional<std::string> Desk::pastes(const std::string& type) {
    for (int i = 0; i < 500 && !std::ranges::contains(person().displays().copied(), type); ++i) std::this_thread::sleep_for(std::chrono::milliseconds{10});
    const auto bytes = person().displays().pastes(type);
    return bytes ? std::optional(std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size())) : std::nullopt;
}
bool Desk::drops(std::uint32_t surface, double x, double y, const std::string& name, const std::string& what) {
    const auto path = s_->in_files(name);
    std::ofstream{path, std::ios::binary} << what;
    return person().drops(surface, x, y, {path});
}
void Desk::chooses(const std::vector<std::pair<std::string, std::string>>& files) {
    std::vector<std::filesystem::path> paths;
    for (const auto& [name, what] : files) std::ofstream{paths.emplace_back(s_->in_files(name)), std::ios::binary} << what;
    const std::lock_guard held{s_->chooser->mutex};
    s_->chooser->files = std::move(paths);
    for (auto& place : s_->places)
        place.displays().chooses([chooser = s_->chooser](const display::Pick& p) {
            std::unique_lock held{chooser->mutex};
            ++chooser->asked, chooser->offered = p.name, chooser->title = p.title;
            chooser->decides.wait(held, [&] { return !chooser->ponders; });
            return chooser->files;
        });
}
void Desk::ponders(bool on) {
    { const std::lock_guard held{s_->chooser->mutex}; s_->chooser->ponders = on; }
    s_->chooser->decides.notify_all();
}
std::size_t Desk::was_asked() const { const std::lock_guard held{s_->chooser->mutex}; return s_->chooser->asked; }
std::string Desk::was_offered() const { const std::lock_guard held{s_->chooser->mutex}; return s_->chooser->offered; }
std::string Desk::was_told() const { const std::lock_guard held{s_->chooser->mutex}; return s_->chooser->title; }
bool Desk::writes_chosen(const std::string& words) {
    if (s_->came.empty()) return false;
    const kal_file file{s_->came.front().file()};
    return kal_fs_write_at(file, words.data(), words.size(), 0) == words.size() && kal_fs_truncate(file, words.size()) == kal_ok;
}
std::string Desk::chosen_holds() const {
    const std::lock_guard held{s_->chooser->mutex};
    if (s_->chooser->files.empty()) return {};
    std::ifstream file{s_->chooser->files.front(), std::ios::binary};
    return std::string{std::istreambuf_iterator<char>{file}, {}};
}
std::optional<opensal::conformance::Sight> Desk::sees(std::uint32_t surface) {
    arrives();
    auto s = person().sees(surface);
    return s ? std::optional(opensal::conformance::Sight{s->width, s->height, std::move(s->pixels)}) : std::nullopt;
}

std::optional<Ended> Desk::ended(std::chrono::seconds most) {
    if (!s_->serves.valid() || s_->serves.wait_for(most) != std::future_status::ready) return std::nullopt;
    return s_->serves.get();
}

static_assert(opensal::conformance::Harness<Desk> && opensal::conformance::Elsewhere<Desk> && opensal::conformance::Chooses<Desk>);

}  // namespace osal
