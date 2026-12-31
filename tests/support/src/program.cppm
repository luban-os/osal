// osal.program: a program with one window at a desk (osal.desk): it draws lines of text of which each can be told from the others.
export module osal.program;

import std;
export import osal.desk;

export namespace osal {

struct Program {
    Desk&                               desk;
    surface::State                      state;
    std::vector<surface::Message>       heard;
    std::uint64_t                       frame { 0 };
    std::uint32_t                       memories { 0 };
    std::vector<std::uint32_t>          picture;
    std::array<std::span<std::byte>, 2> pixels;
    std::array<std::uint32_t, 2>        memory { 0, 0 };
    std::size_t                         next { 0 };

    template <class M> std::optional<M> until(auto is_so, std::chrono::nanoseconds most = std::chrono::seconds{10}) {
        for (const auto end = std::chrono::steady_clock::now() + most; std::chrono::steady_clock::now() < end;) {
            auto m = desk.receive(end - std::chrono::steady_clock::now());
            if (!m) return std::nullopt;
            if (const auto* s = std::get_if<surface::State>(&*m)) state = *s;
            if (const auto* of = std::get_if<M>(&*m); of && is_so(*of)) return *of;
            heard.push_back(*std::move(m));
        }
        return std::nullopt;
    }
    bool opens(std::uint32_t width, std::uint32_t height) {
        desk.send(surface::Open{.surface = 1, .title = "far", .width = width, .height = height});
        if (!until<surface::State>([](const surface::State& s) { return (s.flags & opensal::is::seen) && (s.flags & opensal::is::typed_to); })) return false;
        lays();
        return true;
    }
    // Memory for two pictures of the size there is.
    void lays() {
        picture.assign(std::size_t{state.wide} * state.high, 0xff202020);
        const auto unit = link::Shared::unit(), bytes = (picture.size() * 4 + unit - 1) / unit * unit;
        for (std::size_t i = 0; i < 2; ++i) {
            if (memory[i]) desk.send(provider::Forget{memory[i]});
            pixels[i] = desk.memory(bytes);
            desk.send(provider::Memory{memory[i] = ++memories, bytes});
        }
    }
    std::uint64_t draws(std::vector<std::uint32_t> changed = {}) {
        std::ranges::copy(std::as_bytes(std::span(picture)), pixels[next].begin());
        desk.send(surface::Frame{1, ++frame, state.size, memory[next], 0, state.wide * 4, state.wide, state.high, std::move(changed)});
        next = 1 - next;
        return frame;
    }
    std::optional<surface::Shown> shown(std::uint64_t number) { return until<surface::Shown>([&](const surface::Shown& s) { return s.number == number; }); }
    // Lines of text, as they look: each its own, and so many scrolled away.
    void lines(std::uint32_t from) {
        for (std::uint32_t y = 0; y < state.high; ++y) {
            const auto line = (y + from) / 16, within = (y + from) % 16;
            std::mt19937 random{line};
            for (std::uint32_t x = 0; x < state.wide; ++x) {
                if (x % 8 == 0) random();
                picture[std::size_t{y} * state.wide + x] = within < 12 && x < state.wide * 3 / 4 && (random() >> (within % 7) & 1) ? 0xffd0d0d0 : 0xff202020;
            }
        }
    }
    bool seen(std::chrono::nanoseconds most = std::chrono::seconds{5}) {
        for (const auto end = std::chrono::steady_clock::now() + most; std::chrono::steady_clock::now() < end; std::this_thread::sleep_for(std::chrono::milliseconds{5})) {
            const auto there = desk.person().sees(1);
            if (there && there->width == state.wide && there->pixels == picture) return true;
        }
        return false;
    }
};

}  // namespace osal
