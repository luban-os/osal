// osal.record: what a program and whoever shows its windows say to each other (opensal), written into a file as it passes; and said
// again to a program, with nobody at it. A program that speaks opensal has nothing else to do with a screen or a person, so the
// file is all that happened to its windows.
//
// What a person wrote, copied or chose is not in it: of every text its length alone, letter for letter. Pictures are not either.
export module osal.record;

import std;
export import openhal.link;
export import opensal.surface;

export namespace osal {

namespace link = openhal::link;
namespace surface = opensal::surface;

enum class Side : std::uint8_t { program, provider };
// One message: when it passed, since the first; who said it; and of each handle beside it how long the file is, or 0.
struct Said {
    std::uint64_t              when { 0 };
    Side                       side { Side::program };
    std::vector<std::uint64_t> files;
    surface::Message           message;
};

struct Keeps {
    bool words { false };    // texts as they were: only where the person whose they are says so
};

// Between a program and who shows it: what either says goes on to the other, and is written. It lasts as long as both; `wait` until
// then. The file is whole up to the last message, whatever ends.
class Recorder {
public:
    static std::expected<std::unique_ptr<Recorder>, std::string> between(std::shared_ptr<link::End> program, std::shared_ptr<link::End> provider, const std::filesystem::path& file, Keeps keeps = {});
    ~Recorder();
    void wait();

private:
    struct State;
    explicit Recorder(std::unique_ptr<State> state);
    std::unique_ptr<State> state_;
};

// A message without what is nobody else's: what `Recorder` writes.
surface::Message without_words(surface::Message message);

// All of them, in their order.
class Session {
public:
    static std::expected<Session, std::string> read(const std::filesystem::path& file);
    explicit Session(std::vector<Said> said);
    Session(Session&&) noexcept;
    Session& operator=(Session&&) noexcept;
    ~Session();
    const std::vector<Said>& said() const { return said_; }

private:
    std::vector<Said> said_;
};

// A picture the program gave, as it was when it did: pixels 0xOORRGGBB, row by row.
struct Given {
    std::uint64_t                  when { 0 };      // in the session's time
    std::uint32_t                  surface { 0 };
    std::uint64_t                  number { 0 };
    std::uint32_t                  width { 0 }, height { 0 };
    std::span<const std::uint32_t> pixels;
};
struct Again {
    double                            pace { 1 };      // how fast: 2 is twice as fast as it was
    std::chrono::nanoseconds          patience { std::chrono::seconds{10} };    // for what the program did at this place before
    std::chrono::nanoseconds          rest { std::chrono::milliseconds{50} };     // a program that says nothing for so long has done all there was
    std::function<void(const Given&)> given;
};
// What the provider said is said again to a program, each message at its time, after the program has asked for as much as it had then,
// and where it was at rest then, once it is at rest. Its pictures are seen at the next refresh, as upon the display there was. Until the session is over, or the program is; or why it
// could not go on: the program does something else than it did. At the end a window that is open still is asked to close.
std::expected<void, std::string> say_again(std::shared_ptr<link::End> program, const Session& session, const Again& how = {});

}  // namespace osal

module :private;

import openhal.link.talk;
import openkal.fs;
import openkal.types;
import opensal.keys;

namespace osal {
namespace {

using openhal::link::now;
namespace provider = openhal::provider;
constexpr std::string_view kHead = "opensal.session@0.1\n";

// As many letters, in as many places: who reads the file knows how long a text was, and where its lines end.
std::string letters(std::string_view text) {
    std::string out;
    for (const char c : text)
        if ((static_cast<unsigned char>(c) & 0xc0) != 0x80) out += c == '\n' ? '\n' : 'x';
    return out;
}
std::uint32_t letters_before(std::string_view text, std::uint32_t at) { return static_cast<std::uint32_t>(letters(text.substr(0, std::min<std::size_t>(at, text.size()))).size()); }
// A name is hidden, and what kind of file it is stays: programs go by it. More than five letters or digits are no kind.
std::string named(const std::string& name) {
    const auto dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0) return letters(name);
    const auto kind = std::string_view(name).substr(dot + 1);
    const auto is_plain = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    return kind.empty() || kind.size() > 5 || !std::ranges::all_of(kind, is_plain) ? letters(name) : letters(std::string_view(name).substr(0, dot)) + name.substr(dot);
}
template <class M, class... Ms> concept OneOf = (std::same_as<M, Ms> || ...);
template <class T> constexpr bool is_number = std::is_arithmetic_v<T> || std::is_enum_v<T>;
template <class T> constexpr bool is_number<std::vector<T>> = is_number<T>;

std::uint64_t length_of(const link::Held& handle) {
    kal_node_info info{};
    info.self_size = sizeof info;
    return handle.file() && kal_fs_file_info(kal_file{handle.file()}, kal::fs::field::size, &info) == kal_ok ? info.size : 0;
}

void put(std::vector<std::byte>& out, std::uint64_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) out.push_back(static_cast<std::byte>(value >> (8 * i)));
}

// What a program asks for, and the provider answers after: as many as there were before a message have to be said before it is again.
template <class M> constexpr bool asks = std::same_as<M, surface::Open> || std::same_as<M, surface::Pop> || std::same_as<M, surface::Shut> || std::same_as<M, surface::Pick>
                                      || std::same_as<M, surface::Ask> || std::same_as<M, surface::Drag> || std::same_as<M, surface::Hold> || std::same_as<M, surface::Become>
                                      || std::same_as<M, surface::Resize>;
bool is_asked(const surface::Message& message) {
    return std::visit([]<class M>(const M&) { return asks<M>; }, message);
}
// What a person does; that a pointer is over a window is nothing they do. A program that is gone before it, or before it asked for something, is not as it was; after all of that it
// may end when it likes.
template <class M> constexpr bool acts = std::same_as<M, surface::Key> || std::same_as<M, surface::Text> || std::same_as<M, surface::Wheel>
                                      || std::same_as<M, surface::Touch> || std::same_as<M, surface::Pen> || std::same_as<M, surface::Files> || std::same_as<M, surface::Asked>;
bool is_due(const Said& said) {
    if (said.side == Side::program) return is_asked(said.message) && !std::holds_alternative<surface::Shut>(said.message);
    if (const auto* const pointer = std::get_if<surface::Pointer>(&said.message)) return pointer->does == surface::Does::presses || pointer->does == surface::Does::lets_go;
    return std::visit([]<class M>(const M&) { return acts<M>; }, said.message);
}

}  // namespace

surface::Message without_words(surface::Message message) {
    std::visit([]<class M>(M& m) {
        if constexpr (std::same_as<M, surface::Text>) {
            const auto begin = letters_before(m.text, m.begin), end = letters_before(m.text, m.end);
            m.text = letters(m.text), m.begin = begin, m.end = end;
        } else if constexpr (std::same_as<M, surface::Key>) {
            // A key that writes is any: what a person writes can be read of the keys as well. One that is a command stays.
            constexpr std::uint32_t kX = 45;
            if (opensal::keys::written(m.symbol, m.modifiers) > U' ') m.code = kX, m.symbol = (m.modifiers & opensal::mod::shift) ? 'X' : 'x';
        } else if constexpr (OneOf<M, surface::Open, surface::Title>) m.title = letters(m.title);    // `name` is the program's own
        else if constexpr (std::same_as<M, surface::Pick>) m.title = letters(m.title), m.name = named(m.name);
        else if constexpr (std::same_as<M, surface::Files>) std::ranges::transform(m.names, m.names.begin(), named);
        else if constexpr (std::same_as<M, surface::File>) m.name = named(m.name);
        else if constexpr (std::same_as<M, surface::Reader>) m.who = letters(m.who);
        else if constexpr (std::same_as<M, surface::Speaks>) m.node = letters(m.node);
        else if constexpr (std::same_as<M, provider::There>) m.device = {.kind = m.device.kind};
        else if constexpr (OneOf<M, provider::Ended, provider::Gone>) m.reason = letters(m.reason);
        else if constexpr (std::same_as<M, provider::Refused>) std::ranges::transform(m.reasons, m.reasons.begin(), letters);
        // Names of parts, of kinds of data and of pointers: a specification's or a program's.
        else if constexpr (!OneOf<M, provider::Hello, surface::Cursor, surface::Offer, surface::Ask, surface::Give, surface::Drag>)
            M::members(m, []<class... T>(const T&...) { static_assert((is_number<T> && ...), "a message with a text: whose is it?"); });
    }, message);
    return message;
}

struct Recorder::State {
    std::ofstream           file;
    std::mutex              writing;
    std::uint64_t           first { 0 };
    Keeps                   keeps;
    std::array<std::jthread, 2> passes;

    void write(Side side, const link::Received& received) {
        auto message = surface::decode(received.bytes);
        if (!message) return;    // it goes on, and whoever hears it says what is wrong with it
        const auto bytes = surface::encode(keeps.words ? *message : without_words(*std::move(message)));
        std::vector<std::byte> record;
        const std::lock_guard held{writing};
        const auto            at = now();    // here, as the other side writes too: what is written later is later
        if (first == 0) first = at;
        put(record, bytes.size(), 4), put(record, at - first, 8), put(record, static_cast<std::uint64_t>(side), 1), put(record, received.handles.size(), 1);
        for (const auto& handle : received.handles) put(record, length_of(handle), 8);
        record.insert(record.end(), bytes.begin(), bytes.end());
        file.write(reinterpret_cast<const char*>(record.data()), static_cast<std::streamsize>(record.size()));
        file.flush();
    }
};

Recorder::Recorder(std::unique_ptr<State> state) : state_{std::move(state)} {}
Recorder::~Recorder() = default;
void Recorder::wait() {
    for (auto& each : state_->passes)
        if (each.joinable()) each.join();
}

std::expected<std::unique_ptr<Recorder>, std::string> Recorder::between(std::shared_ptr<link::End> program, std::shared_ptr<link::End> provider, const std::filesystem::path& file, Keeps keeps) {
    auto state = std::make_unique<State>();
    state->file.open(file, std::ios::binary | std::ios::trunc);
    state->file << kHead << std::flush;
    if (!state->file) return std::unexpected(std::format("{} cannot be written", file.string()));
    state->keeps = keeps;
    // Each way is a thread of its own. Where one side is gone the other is let go: both threads end, and the connections with them.
    const auto pass = [at = state.get()](Side side, std::shared_ptr<link::End> from, std::shared_ptr<link::End> to) {
        return std::jthread([=]() mutable {
            while (const auto received = from->receive()) {
                at->write(side, *received);
                if (!to->send(received->bytes, received->handles)) break;
            }
            from->shut(), to->shut();
            from.reset(), to.reset();
        });
    };
    state->passes = {pass(Side::program, program, provider), pass(Side::provider, provider, program)};
    return std::unique_ptr<Recorder>{new Recorder{std::move(state)}};
}

Session::Session(std::vector<Said> said) : said_{std::move(said)} {}
Session::Session(Session&&) noexcept = default;
Session& Session::operator=(Session&&) noexcept = default;
Session::~Session() = default;

std::expected<Session, std::string> Session::read(const std::filesystem::path& file) {
    std::ifstream in{file, std::ios::binary};
    std::string   all{std::istreambuf_iterator<char>{in}, {}};
    if (!all.starts_with(kHead)) return std::unexpected(std::format("{} is no session of windows", file.string()));
    std::vector<Said> out;
    const auto bytes = std::as_bytes(std::span(all)).subspan(kHead.size());
    const auto number = [&](std::size_t at, int of) {
        std::uint64_t v = 0;
        for (int i = 0; i < of; ++i) v |= std::to_integer<std::uint64_t>(bytes[at + static_cast<std::size_t>(i)]) << (8 * i);
        return v;
    };
    for (std::size_t at = 0; at + 14 <= bytes.size();) {
        const auto length = number(at, 4), handles = number(at + 13, 1);
        if (length > link::End::kMostBytes || handles > link::End::kMostHandles) return std::unexpected("it has a message that is too long");
        const auto begins = at + 14 + handles * 8;
        if (begins + length > bytes.size()) break;    // whoever wrote it ended in the middle
        auto message = surface::decode(bytes.subspan(begins, length));
        if (!message) return std::unexpected(std::format("it has what is no message: {}", message.error()));
        Said said{.when = std::max(number(at + 4, 8), out.empty() ? 0 : out.back().when), .side = number(at + 12, 1) == 0 ? Side::program : Side::provider, .files = {}, .message = *std::move(message)};
        for (std::uint64_t i = 0; i < handles; ++i) said.files.push_back(number(at + 14 + i * 8, 8));
        out.push_back(std::move(said));
        at = begins + length;
    }
    return Session{std::move(out)};
}

namespace {

class Player {
public:
    Player(std::shared_ptr<link::End> program, const Again& how) : end_{program}, how_{how}, inbox_{std::move(program)} {}

    std::expected<void, std::string> plays(const std::vector<Said>& session) {
        const auto    begun = now();
        const auto    patience = static_cast<std::uint64_t>(how_.patience.count());
        const auto    due_last = std::ranges::find_last_if(session, is_due).begin();
        std::uint64_t spoke = 0;    // the program, last
        for (auto at = session.begin(); at != session.end(); ++at) {
            const auto& said = *at;
            if (said.side == Side::program) {
                if (is_asked(said.message)) ++before_;
                spoke = said.when;
                continue;
            }
            if (std::holds_alternative<surface::Shown>(said.message)) continue;    // each picture has its own answer
            // Its time, and as much asked for as there was before it.
            at_ = said.when;
            const auto due = begun + static_cast<std::uint64_t>(static_cast<double>(said.when) / how_.pace), until = std::max(now(), due) + patience;
            const bool rested = spoke != 0 && said.when - spoke >= static_cast<std::uint64_t>(how_.rest.count());
            const auto second = static_cast<double>(said.when) / 1e9;
            while (!inbox_.over() && (now() < due || asked_ < before_ || (rested && !at_rest()))) {
                if (now() > until && asked_ < before_) return std::unexpected(std::format("at {:.3f} s the program had asked {} times for something, and now {} times", second, before_, asked_));
                if (now() > until) return std::unexpected(std::format("at {:.3f} s the program was at rest, and now it is not", second));
                hears(now() < due ? due : now() + 10'000'000);
            }
            if (inbox_.over()) {
                if (due_last != session.end() && at <= due_last) return std::unexpected(std::format("the program was gone at {:.3f} s", second));
                return {};
            }
            if (const auto* const state = std::get_if<surface::State>(&said.message); state && state->refresh) refresh_ = state->refresh;
            say(said);
        }
        // What it still draws.
        spoke_ = now();
        for (const auto last = spoke_ + 20 * static_cast<std::uint64_t>(how_.rest.count()); !inbox_.over() && !at_rest() && now() < last;) hears(now() + 10'000'000);
        for (const auto surface : open_) end_->send(surface::encode(surface::Asked{surface}));
        for (const auto last = now() + 20 * static_cast<std::uint64_t>(how_.rest.count()); !open_.empty() && !inbox_.over() && now() < last;) hears(now() + 10'000'000);
        return {};
    }

private:
    bool at_rest() const { return drawn_.empty() && now() - spoke_ >= static_cast<std::uint64_t>(how_.rest.count()); }
    // One message, or none until then. A picture that came is seen at the next refresh.
    bool hears(std::uint64_t until) {
        if (!drawn_.empty() && now() >= sees_) {
            for (const auto& each : std::exchange(drawn_, {})) end_->send(surface::encode(surface::Shown{each.surface, each.number, now()}));
        }
        const auto end = drawn_.empty() ? until : std::min(until, sees_), at = now();
        auto       received = inbox_.wait(std::chrono::nanoseconds{end > at ? end - at : 0});
        if (!received) return false;
        spoke_ = now();
        auto message = surface::decode(received->bytes);
        if (!message) return true;
        if (is_asked(*message)) ++asked_;
        if (const auto* opened = std::get_if<surface::Open>(&*message)) open_.insert(opened->surface);
        if (const auto* shut = std::get_if<surface::Shut>(&*message)) open_.erase(shut->surface);
        if (const auto* m = std::get_if<provider::Memory>(&*message); m && received->handles.size() == 1) {
            if (auto mapped = link::Shared::map(received->handles[0], m->bytes, false)) memories_[m->memory] = *std::move(mapped);
        } else if (const auto* f = std::get_if<provider::Forget>(&*message)) memories_.erase(f->memory);
        else if (const auto* f = std::get_if<surface::Frame>(&*message)) given(*f);
        return true;
    }
    void given(const surface::Frame& f) {
        const auto memory = memories_.find(f.memory);
        if (how_.given && memory != memories_.end() && f.stride >= std::uint64_t{f.width} * 4 && f.height > 0 && f.offset <= memory->second->size()
            && std::uint64_t{f.stride} * (f.height - 1) + std::uint64_t{f.width} * 4 <= memory->second->size() - f.offset) {
            pixels_.resize(std::size_t{f.width} * f.height);
            for (std::uint32_t y = 0; y < f.height; ++y)
                std::memcpy(pixels_.data() + std::size_t{y} * f.width, memory->second->bytes().data() + f.offset + std::uint64_t{y} * f.stride, std::size_t{f.width} * 4);
            how_.given({at_, f.surface, f.number, f.width, f.height, pixels_});
        }
        if (drawn_.empty()) {
            const auto each = std::max<std::uint64_t>(static_cast<std::uint64_t>(1e12 / refresh_ / how_.pace), 1);
            sees_ = (now() / each + 1) * each;
        }
        drawn_.push_back({f.surface, f.number, 0});
    }
    // What a person gave is not in the session: as much of it, of letters.
    std::shared_ptr<link::Shared> letters_of(std::uint64_t length) {
        const auto unit = link::Shared::unit();
        auto       made = link::Shared::make((std::max<std::uint64_t>(length, 1) + unit - 1) / unit * unit);
        if (!made) return nullptr;
        std::ranges::fill((*made)->bytes(), std::byte{'x'});
        kal_fs_truncate(kal_file{(*made)->file().file()}, length);
        return made_.emplace_back(*std::move(made));
    }
    void say(const Said& said) {
        const auto post = [&](const surface::Message& message, std::optional<std::uint64_t> file = {}) {
            const auto with = file ? letters_of(*file) : nullptr;
            end_->send(surface::encode(message), with ? std::span(&with->file(), 1) : std::span<const link::Held>{});
        };
        if (std::holds_alternative<surface::Reader>(said.message)) return;    // nobody reads
        const auto* const files = std::get_if<surface::Files>(&said.message);
        if (!files || said.files.size() < 2) return post(said.message, said.files.empty() ? std::nullopt : std::optional(said.files.front()));
        for (std::size_t i = 0; i < said.files.size() && i < files->names.size(); ++i) post(surface::Files{files->number, {files->names[i]}, files->more || i + 1 < said.files.size()}, said.files[i]);
    }

    std::shared_ptr<link::End>                              end_;
    const Again&                                            how_;
    std::uint64_t                                           before_ { 0 }, asked_ { 0 }, at_ { 0 }, spoke_ { 0 };
    std::map<std::uint32_t, std::shared_ptr<link::Shared>> memories_;
    std::vector<std::shared_ptr<link::Shared>>             made_;
    std::set<std::uint32_t>                                open_;      // windows, not popups
    std::vector<std::uint32_t>                              pixels_;
    std::vector<surface::Shown>                             drawn_;    // not seen yet
    std::uint64_t                                           sees_ { 0 };
    std::uint32_t                                           refresh_ { 60'000 };    // thousandths of a hertz
    link::Inbox                                             inbox_;
};

}  // namespace

std::expected<void, std::string> say_again(std::shared_ptr<link::End> program, const Session& session, const Again& how) {
    if (!(how.pace > 0) || !std::isfinite(how.pace)) return std::unexpected("a pace is more than nothing");
    return Player{std::move(program), how}.plays(session.said());
}

}  // namespace osal
