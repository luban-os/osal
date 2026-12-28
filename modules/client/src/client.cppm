// osal.client: a program's side of a provider of surfaces (opensal): the conversation, a window with its pictures, and what is
// handed over. Over openkal alone, so also part of an image.
export module osal.client;

import std;
export import openhal.client.user;
export import opensal.surface;

export namespace osal::client {

namespace link = openhal::link;
namespace surface = opensal::surface;
using openhal::client::Memory;

class Surfaces : public openhal::client::User {
public:
    // The provider OPENSAL names, or `osal`, which is then started with these words. `woken` is called, on a thread of its own,
    // when something has come.
    static std::expected<std::shared_ptr<Surfaces>, std::string> open(std::function<void()> woken = {}, std::span<const std::string> words = {});
    // The provider at the other end.
    static std::expected<std::shared_ptr<Surfaces>, std::string> at(link::Provider provider, std::function<void()> woken = {});

    // False when the provider is gone. The handles stay the caller's.
    bool say(const surface::Message& message, std::span<const link::Held> handles = {}) { return post(surface::encode(message), handles); }
    // The next message, if there is one, or comes within so long. `handles`: where those that came with it are put.
    std::optional<surface::Message> next(std::vector<link::Held>* handles = nullptr) { return wait(std::chrono::nanoseconds{0}, handles); }
    std::optional<surface::Message> wait(std::chrono::nanoseconds most, std::vector<link::Held>* handles = nullptr);
    // One that no surface has had.
    std::uint32_t number() { return ++last_; }
    // What comes about this surface, on the thread that reads and before anybody hears it: for one whose pictures are shown by a
    // thread of its own, whatever the program waits for meanwhile. Without `seen` no more: it is not being called when this returns.
    void watch(std::uint32_t surface, std::function<void(const surface::Message&)> seen);

private:
    struct Watches;
    Surfaces(link::Provider provider, std::function<void()> woken, std::shared_ptr<Watches> watches);
    std::atomic<std::uint32_t> last_ { 0 };
    std::shared_ptr<Watches>   watches_;
};

// A picture to be drawn: rows of blue, green, red and opacity, colours multiplied by it.
struct Canvas {
    std::span<std::byte>       bytes;
    std::uint32_t              stride { 0 }, width { 0 }, height { 0 };    // device pixels
    std::vector<opensal::Rect> stale;     // what others changed since this one was drawn; all of it when it is new
    std::uint32_t* row(std::uint32_t y) const { return reinterpret_cast<std::uint32_t*>(bytes.data() + std::size_t{stride} * y); }
};

// A surface and its pictures: two, of which one is drawn while the other is seen. It is shut with this object.
class Window {
public:
    // The number is chosen here, unless one is said.
    Window(std::shared_ptr<Surfaces> of, surface::Open open);
    Window(std::shared_ptr<Surfaces> of, surface::Pop pop);
    // The same surface, as it stands: for whoever draws its pictures from now on, in the place of the one it was opened by. It
    // is told what is said of it apart, and does not shut it.
    struct Same {};
    Window(const Window& other, Same) : of_{other.of_}, number_{other.number_}, shuts_{false}, state_{other.state_}, gone_{other.gone_}, waits_{other.waits_}, frames_{other.frames_} {}
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    std::uint32_t number() const { return number_; }
    // As it was last said to be; a size of the number 0 while nothing was.
    const surface::State& state() const { return state_; }
    // Why it is no more, once it is.
    const std::optional<std::string>& gone() const { return gone_; }
    // What was said; true where it was of this one's state or its pictures, which are kept here.
    bool hear(const surface::Message& message);

    // The last picture is not shown yet.
    bool waits() const { return waits_; }
    // One may be shown now.
    bool ready() const { return !waits_ && !gone_ && state_.size != 0 && (state_.flags & opensal::is::seen) != 0; }
    // The next to be drawn, of the size it has: none while the last one is not shown, or nobody sees it.
    std::optional<Canvas> next();
    // It is drawn: what of it is other than in the last one, in device pixels; all where nothing is named.
    void show(std::vector<opensal::Rect> changed = {});
    // The same for a picture that is not drawn here, but lies in memory the provider was given: false where it cannot be shown now.
    bool show(const Memory& memory, std::uint64_t offset, std::uint32_t stride, std::vector<opensal::Rect> changed = {});

private:
    struct One {
        std::shared_ptr<Memory> memory;
        std::uint32_t           width { 0 }, height { 0 };
    };
    void say(std::uint32_t memory, std::uint64_t offset, std::uint32_t stride, std::span<const opensal::Rect> changed);

    std::shared_ptr<Surfaces>  of_;
    std::uint32_t              number_;
    bool                       shuts_ { true };
    surface::State             state_;
    std::optional<std::string> gone_;
    std::array<One, 2>         two_;
    std::size_t                draws_ { 0 };
    std::vector<opensal::Rect> last_;    // what the last one changed
    bool                       waits_ { false };
    std::uint64_t              frames_ { 0 };
};

// What was given, or nothing where it was not.
std::optional<std::vector<std::byte>> content(const surface::Give& give, std::span<const link::Held> handles);
// The answer to who asks for what this program offered; none: it has it no longer.
void give(Surfaces& to, const surface::Ask& ask, std::optional<std::span<const std::byte>> what);

}  // namespace osal::client

module :private;

namespace osal::client {

struct Surfaces::Watches {
    std::mutex                                                              mutex;
    std::map<std::uint32_t, std::function<void(const surface::Message&)>> all;

    void see(const link::Received& received) {
        const std::lock_guard held{mutex};
        const auto message = all.empty() ? std::unexpected(std::string{}) : surface::decode(received.bytes);
        if (!message) return;
        const auto number = std::visit([]<class M>(const M& m) -> std::uint32_t {
            if constexpr (std::same_as<M, openhal::provider::Gone>) return m.number;
            else if constexpr (requires { m.surface; }) return m.surface;
            else return 0;
        }, *message);
        if (const auto of = all.find(number); of != all.end()) of->second(*message);
    }
};

Surfaces::Surfaces(link::Provider provider, std::function<void()> woken, std::shared_ptr<Watches> watches)
    : User{std::move(provider), std::move(woken), [watches](const link::Received& received) { watches->see(received); }}, watches_{watches} {}

void Surfaces::watch(std::uint32_t surface, std::function<void(const surface::Message&)> seen) {
    const std::lock_guard held{watches_->mutex};
    if (seen) watches_->all.insert_or_assign(surface, std::move(seen));
    else watches_->all.erase(surface);
}

std::expected<std::shared_ptr<Surfaces>, std::string> Surfaces::open(std::function<void()> woken, std::span<const std::string> words) {
    return link::reach(opensal::kVariable, "osal", words).and_then([&](link::Provider provider) { return at(std::move(provider), std::move(woken)); });
}

std::expected<std::shared_ptr<Surfaces>, std::string> Surfaces::at(link::Provider provider, std::function<void()> woken) {
    std::shared_ptr<Surfaces> made{new Surfaces{std::move(provider), std::move(woken), std::make_shared<Watches>()}};
    return made->meet().and_then([&]() -> std::expected<std::shared_ptr<Surfaces>, std::string> {
        if (!std::ranges::contains(made->hello().interfaces, opensal::kInterface)) return std::unexpected("the provider shows no surfaces, or those of another version");
        return made;
    });
}

std::optional<surface::Message> Surfaces::wait(std::chrono::nanoseconds most, std::vector<link::Held>* handles) {
    auto received = heard(most);
    if (!received) return std::nullopt;
    if (handles) *handles = std::move(received->handles);
    auto message = surface::decode(received->bytes);
    if (!message) return openhal::provider::Ended{std::format("the surfaces' provider said what is no message: {}", message.error())};
    return *std::move(message);
}

Window::Window(std::shared_ptr<Surfaces> of, surface::Open open) : of_{std::move(of)}, number_{open.surface ? open.surface : (open.surface = of_->number())} { of_->say(open); }
Window::Window(std::shared_ptr<Surfaces> of, surface::Pop pop) : of_{std::move(of)}, number_{pop.surface ? pop.surface : (pop.surface = of_->number())} { of_->say(pop); }
Window::~Window() {
    if (shuts_ && !gone_) of_->say(surface::Shut{number_});
}

bool Window::hear(const surface::Message& message) {
    if (const auto* s = std::get_if<surface::State>(&message); s && s->surface == number_) return state_ = *s, true;
    if (const auto* s = std::get_if<surface::Shown>(&message); s && s->surface == number_) return waits_ = waits_ && s->number != frames_, true;
    if (const auto* g = std::get_if<openhal::provider::Gone>(&message); g && g->number == number_) return gone_ = g->reason, true;
    return false;
}

std::optional<Canvas> Window::next() {
    if (!ready()) return std::nullopt;
    auto&      one = two_[draws_];
    const auto width = state_.wide, height = state_.high, stride = width * 4;
    // What this one lacks is what the last one changed, where that was a picture of this size.
    const auto& before = two_[1 - draws_];
    const bool  fresh = !one.memory || one.width != width || one.height != height || before.width != width || before.height != height;
    if (!one.memory || one.memory->bytes().size() < std::uint64_t{stride} * height) {
        auto memory = Memory::share(of_, std::uint64_t{stride} * height);
        if (!memory) return std::nullopt;
        one.memory = *std::move(memory);
    }
    one.width = width, one.height = height;
    return Canvas{one.memory->bytes(), stride, width, height, fresh ? std::vector{opensal::Rect{0, 0, static_cast<std::int32_t>(width), static_cast<std::int32_t>(height)}} : last_};
}

void Window::say(std::uint32_t memory, std::uint64_t offset, std::uint32_t stride, std::span<const opensal::Rect> changed) {
    surface::Frame f{number_, ++frames_, state_.size, memory, offset, stride, state_.wide, state_.high, {}};
    for (const auto& r : changed)
        for (const auto v : {r.x, r.y, r.width, r.height}) f.changed.push_back(static_cast<std::uint32_t>(v));
    waits_ = of_->say(f);
}

void Window::show(std::vector<opensal::Rect> changed) {
    const auto& one = two_[draws_];
    // It was drawn for the size of a moment ago, and the surface has another by now.
    if (one.width != state_.wide || one.height != state_.high || !ready()) return;
    if (changed.size() > 200) changed.clear();
    say(one.memory->id(), 0, one.width * 4, changed);
    if (changed.empty()) changed.push_back({0, 0, static_cast<std::int32_t>(one.width), static_cast<std::int32_t>(one.height)});
    last_ = std::move(changed);
    draws_ = 1 - draws_;
}

bool Window::show(const Memory& memory, std::uint64_t offset, std::uint32_t stride, std::vector<opensal::Rect> changed) {
    if (!ready()) return false;
    say(memory.id(), offset, stride, changed);
    return waits_;
}

std::optional<std::vector<std::byte>> content(const surface::Give& give, std::span<const link::Held> handles) {
    if (!give.there || handles.size() != 1) return std::nullopt;
    if (give.bytes == 0) return std::vector<std::byte>{};
    const auto shared = link::Shared::map(handles[0], give.bytes, false);
    if (!shared) return std::nullopt;
    const auto bytes = (*shared)->bytes();
    return std::vector<std::byte>{bytes.begin(), bytes.end()};
}

void give(Surfaces& to, const surface::Ask& ask, std::optional<std::span<const std::byte>> what) {
    if (what && what->empty()) what.reset();
    const auto unit = link::Shared::unit();
    const auto memory = what ? link::Shared::make((what->size() + unit - 1) / unit * unit) : std::unexpected(std::string{});
    if (!memory) return void(to.say(surface::Give{ask.number, ask.type, false, 0}));
    std::ranges::copy(*what, (*memory)->bytes().begin());
    to.say(surface::Give{ask.number, ask.type, true, what->size()}, std::span(&(*memory)->file(), 1));
}

}  // namespace osal::client
