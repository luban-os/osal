// osal.headless: surfaces nobody sees. They lie in memory, and the person at them is whoever holds this: a test, or one that
// uses a program by its windows. The person's screen, keyboard and clipboard are not touched.
export module osal.headless;

import std;
export import openhal.display.headless;
export import osal.stage;
export import opensal;

export namespace osal {

class Headless {
public:
    struct Options {
        std::uint32_t density { opensal::kDensity };                            // of every surface
        std::uint32_t width { 1920 }, height { 1080 };                         // of the screen they are upon, in device pixels
        bool          paced { true };                                           // a frame is shown sixty times a second at most
        std::uint64_t most_pixels { 1ull << 26 };                               // of all its surfaces together, which are held here
        std::vector<std::string> read_in { "openmui.tree@0.1" };                // the protocols in which who cannot see has them read
    };
    Headless();
    explicit Headless(Options options);
    ~Headless();
    Headless(const Headless&) = delete;
    Headless& operator=(const Headless&) = delete;

    // The displays for one program; again for the next, or for the same one where it comes back (`Showing`). They are one's at a time:
    // while somebody is shown there they cannot be had, by the one who has them either.
    Raise stage();

    // What there is to be seen.
    struct Window {
        std::uint32_t surface { 0 };
        std::string   title;
        std::uint32_t width { 0 }, height { 0 };                               // logical pixels, as every place here
        std::uint64_t frames { 0 };                                             // shown so far
    };
    std::vector<Window>          windows() const;
    std::optional<display::Seen> sees(std::uint32_t surface) const;             // device pixels

    // What a person does; false where there is no such surface, or no such key.
    bool points(std::uint32_t surface, double x, double y);
    bool presses(std::uint32_t surface, std::uint32_t button, bool down);       // by openhal's number of the button
    bool clicks(std::uint32_t surface, double x, double y, std::uint32_t button = opensal::button::left, int times = 1);
    bool turns(std::uint32_t surface, double x, double y, std::int32_t right, std::int32_t down);    // a wheel, in notches
    bool keys(std::uint32_t surface, std::uint32_t code, bool down);            // by its place
    bool strikes(std::uint32_t surface, std::string_view chord);                // `Ctrl+S`, pressed and let go
    // Text, as an input method gives it where the program wants text, and by keys where it does not and they have it.
    bool writes(std::uint32_t surface, std::string_view text);
    bool closes(std::uint32_t surface);
    bool resizes(std::uint32_t surface, std::uint32_t width, std::uint32_t height);
    bool drops(std::uint32_t surface, double x, double y, std::vector<std::filesystem::path> files);
    // The clipboard, which is this one's own.
    void                       copies(std::string_view text);
    std::optional<std::string> pastes();                                        // what the program has put there

    display::Headless& displays() { return displays_; }

private:
    struct Shape { display::Seen seen; std::uint32_t display { 0 }; };
    std::optional<Shape> shape(std::uint32_t surface) const;

    Options           options_;
    display::Headless displays_;
    std::mutex                  lock_;
    std::condition_variable     free_;
    bool                        taken_ { false };
    std::jthread                serves_;
};

// A picture as a PNG file, for who looks at files.
std::vector<std::byte> png(const display::Seen& seen);

}  // namespace osal

module :private;

import opensal.keys;

namespace osal {
namespace {

using openhal::input::Event;
namespace ev = openhal::input::ev;
constexpr std::string_view kText = "text/plain;charset=utf-8";

std::vector<std::byte> bytes_of(std::string_view s) {
    const auto b = std::as_bytes(std::span(s));
    return {b.begin(), b.end()};
}

// The characters of UTF-8, each of which is one or the text is none.
std::optional<std::u32string> characters(std::string_view s) {
    std::u32string out;
    for (std::size_t i = 0; i < s.size();) {
        const auto first = static_cast<unsigned char>(s[i]);
        const std::size_t length = first < 0x80 ? 1 : first >= 0xf0 ? 4 : first >= 0xe0 ? 3 : first >= 0xc0 ? 2 : 0;
        if (length == 0 || i + length > s.size()) return std::nullopt;
        char32_t c = length == 1 ? first : first & (0xffu >> (length + 1));
        for (std::size_t k = 1; k < length; ++k) {
            if ((static_cast<unsigned char>(s[i + k]) & 0xc0) != 0x80) return std::nullopt;
            c = c << 6 | (static_cast<unsigned char>(s[i + k]) & 0x3f);
        }
        out.push_back(c);
        i += length;
    }
    return out;
}

}  // namespace

Headless::Headless(Options options)
    : options_{options}, displays_{{.lends = true, .density = options.density, .screen_width = options.width, .screen_height = options.height, .paced = options.paced, .most_pixels = options.most_pixels, .read_in = options.read_in}} {}
Headless::Headless() : Headless{Options{}} {}
Headless::~Headless() = default;

Raise Headless::stage() {
    return [this](std::function<void()> woken) -> std::expected<std::unique_ptr<Stage>, std::string> {
        // The one before has ended, or is about to; a second beside it would hear what is meant for it.
        {
            std::unique_lock held{lock_};
            if (!free_.wait_for(held, std::chrono::seconds{2}, [&] { return !taken_; })) return std::unexpected("somebody is shown there");
            taken_ = true;
        }
        auto ends = link::End::pair();
        if (!ends) {
            const std::lock_guard held{lock_};
            return taken_ = false, std::unexpected(ends.error());
        }
        serves_ = {};
        serves_ = std::jthread{[this, end = std::move(ends->second)]() mutable {
            display::serve(std::move(end), displays_);
            const std::lock_guard held{lock_};
            taken_ = false;
            free_.notify_all();
        }};
        return provided_by({std::move(ends->first), nullptr})(std::move(woken));
    };
}

std::vector<Headless::Window> Headless::windows() const {
    std::vector<Window> all;
    for (const auto d : displays_.displays()) {
        if (d < display::kAskedFor) continue;
        const auto seen = displays_.sees(d);
        if (seen) all.push_back({d - display::kAskedFor, displays_.title(d), opensal::logical_of(seen->width, options_.density), opensal::logical_of(seen->height, options_.density), seen->frames});
    }
    return all;
}
std::optional<Headless::Shape> Headless::shape(std::uint32_t surface) const {
    auto seen = displays_.sees(display::kAskedFor + surface);
    return seen ? std::optional(Shape{*std::move(seen), display::kAskedFor + surface}) : std::nullopt;
}
std::optional<display::Seen> Headless::sees(std::uint32_t surface) const { return displays_.sees(display::kAskedFor + surface); }

bool Headless::points(std::uint32_t surface, double x, double y) {
    const auto s = shape(surface);
    if (!s) return false;
    const auto axis = [&](double logical, std::uint32_t size) {
        const auto last = std::max(size - 1., 1.);
        return static_cast<std::uint32_t>(std::lround(std::clamp(logical * options_.density / opensal::kDensity, 0., last) * input::kAxisMost / last));
    };
    displays_.points(s->display, axis(x, s->seen.width), axis(y, s->seen.height));
    return true;
}
bool Headless::presses(std::uint32_t surface, std::uint32_t button, bool down) {
    const auto s = shape(surface);
    if (s) displays_.presses(s->display, {{ev::key, static_cast<std::uint16_t>(button), down}});
    return s.has_value();
}
bool Headless::clicks(std::uint32_t surface, double x, double y, std::uint32_t button, int times) {
    if (!points(surface, x, y)) return false;
    for (int i = 0; i < times; ++i) presses(surface, button, true), presses(surface, button, false);
    return true;
}
bool Headless::turns(std::uint32_t surface, double x, double y, std::int32_t right, std::int32_t down) {
    if (!points(surface, x, y)) return false;
    std::vector<Event> turned;
    if (right) turned.push_back({ev::rel, ev::rel_hwheel_hi, right * 120});
    if (down) turned.push_back({ev::rel, ev::rel_wheel_hi, -down * 120});
    displays_.presses(display::kAskedFor + surface, std::move(turned));
    return true;
}
bool Headless::keys(std::uint32_t surface, std::uint32_t code, bool down) {
    const auto s = shape(surface);
    if (s) displays_.types(s->display, {{ev::key, static_cast<std::uint16_t>(code), down}});
    return s.has_value();
}
bool Headless::strikes(std::uint32_t surface, std::string_view chord) {
    const auto what = opensal::keys::chord_of(chord);
    const auto key = what ? opensal::keys::stroke_of(what->symbol) : std::nullopt;
    if (!key || !shape(surface)) return false;
    // `Ctrl+S` is how the key is called: Shift is held where it is said, or where a character asks for it and no command does.
    const bool is_called = (what->symbol >= 'A' && what->symbol <= 'Z') && what->modifiers & (opensal::mod::ctrl | opensal::mod::alt | opensal::mod::super);
    std::vector<std::uint32_t> held;
    for (const auto& [m, code] : {std::pair{opensal::mod::ctrl, 29u}, {opensal::mod::alt, 56u}, {opensal::mod::super, 125u}, {opensal::mod::altgr, 100u}, {opensal::mod::shift, 42u}})
        if (what->modifiers & m || (m == opensal::mod::shift && key->shift && !is_called)) held.push_back(code);
    for (const auto code : held) keys(surface, code, true);
    keys(surface, key->code, true), keys(surface, key->code, false);
    for (const auto code : held | std::views::reverse) keys(surface, code, false);
    return true;
}
bool Headless::writes(std::uint32_t surface, std::string_view text) {
    const auto all = characters(text);
    if (!all || !shape(surface)) return false;
    if (displays_.wants_text(display::kAskedFor + surface)) {
        // A line's end is a key, also where text is written.
        bool first = true;
        for (const auto part : text | std::views::split('\n')) {
            if (!std::exchange(first, false)) strikes(surface, "Enter");
            const std::string_view piece{part.begin(), part.end()};
            for (std::size_t at = 0; at < piece.size();) {    // what one message holds, and no character in two
                auto end = std::min(piece.size(), at + 3000);
                while (end < piece.size() && (static_cast<unsigned char>(piece[end]) & 0xc0) == 0x80) --end;
                displays_.writes(display::kAskedFor + surface, std::string(piece.substr(at, end - at)));
                at = end;
            }
        }
        return true;
    }
    std::vector<opensal::keys::Stroke> strokes;
    for (const auto c : *all) {
        const auto stroke = opensal::keys::stroke_of(opensal::keys::symbol_of(c));
        if (!stroke) return false;    // which no key of the keyboard has
        strokes.push_back(*stroke);
    }
    for (const auto& s : strokes) {
        if (s.shift) keys(surface, 42, true);
        keys(surface, s.code, true), keys(surface, s.code, false);
        if (s.shift) keys(surface, 42, false);
    }
    return true;
}
bool Headless::closes(std::uint32_t surface) {
    const auto s = shape(surface);
    if (s) displays_.closes(s->display);
    return s.has_value();
}
bool Headless::resizes(std::uint32_t surface, std::uint32_t width, std::uint32_t height) {
    const auto s = shape(surface);
    if (s) displays_.resizes(s->display, opensal::device(width, options_.density), opensal::device(height, options_.density));
    return s.has_value();
}
bool Headless::drops(std::uint32_t surface, double x, double y, std::vector<std::filesystem::path> files) {
    const auto s = shape(surface);
    const auto pixels = [&](double v) { return static_cast<std::uint32_t>(std::max(0l, std::lround(v * options_.density / opensal::kDensity))); };
    if (s) displays_.drops(s->display, pixels(x), pixels(y), std::move(files));
    return s.has_value();
}
void Headless::copies(std::string_view text) { displays_.copies(std::string(kText), bytes_of(text)); }
std::optional<std::string> Headless::pastes() {
    const auto bytes = displays_.pastes(kText);
    return bytes ? std::optional(std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size())) : std::nullopt;
}

// ── a PNG ───────────────────────────────────────────────────────────
namespace {

constexpr auto kCrc = [] {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t n = 0; n < 256; ++n) {
        auto c = n;
        for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
        table[n] = c;
    }
    return table;
}();

void put32(std::vector<std::byte>& out, std::uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8) out.push_back(static_cast<std::byte>(v >> shift));
}
void chunk(std::vector<std::byte>& out, std::string_view name, std::span<const std::byte> bytes) {
    put32(out, static_cast<std::uint32_t>(bytes.size()));
    const auto from = out.size();
    for (const char c : name) out.push_back(static_cast<std::byte>(c));
    out.insert(out.end(), bytes.begin(), bytes.end());
    auto crc = ~0u;
    for (auto i = from; i < out.size(); ++i) crc = kCrc[(crc ^ std::to_integer<std::uint32_t>(out[i])) & 0xff] ^ (crc >> 8);
    put32(out, ~crc);
}

// Deflate (RFC 1951) with its fixed codes: what windows are made of repeats, and that is found by the last place of three bytes.
class Deflate {
public:
    std::vector<std::byte> out;
    explicit Deflate(std::span<const std::byte> in) {
        constexpr std::size_t kFarthest = 32768, kLongest = 258;
        bits(3, 3);    // the last block, of fixed codes
        std::vector<std::uint32_t> last(1u << 15, ~0u);
        for (std::size_t i = 0; i < in.size();) {
            std::size_t length = 0, back = 0;
            if (i + 3 <= in.size()) {
                const auto n = [&](std::size_t k) { return std::to_integer<std::uint32_t>(in[i + k]); };
                auto& slot = last[((n(0) << 16 | n(1) << 8 | n(2)) * 2654435761u) >> 17];
                if (slot != ~0u && i - slot <= kFarthest) {
                    back = i - slot;
                    while (length < kLongest && i + length < in.size() && in[slot + length] == in[i + length]) ++length;
                }
                slot = static_cast<std::uint32_t>(i);
            }
            if (length < 3) literal(std::to_integer<std::uint32_t>(in[i++]));
            else match(static_cast<std::uint32_t>(length), static_cast<std::uint32_t>(back)), i += length;
        }
        literal(256);
        if (count_) out.push_back(static_cast<std::byte>(held_));
    }

private:
    std::uint32_t held_ { 0 }, count_ { 0 };
    void bits(std::uint32_t value, std::uint32_t n) {
        for (held_ |= value << count_, count_ += n; count_ >= 8; held_ >>= 8, count_ -= 8) out.push_back(static_cast<std::byte>(held_));
    }
    void code(std::uint32_t value, std::uint32_t n) {    // a code goes from its highest bit on
        std::uint32_t turned = 0;
        for (std::uint32_t i = 0; i < n; ++i) turned |= (value >> i & 1) << (n - 1 - i);
        bits(turned, n);
    }
    void literal(std::uint32_t v) {
        if (v < 144) code(0x30 + v, 8);
        else if (v < 256) code(0x190 + v - 144, 9);
        else if (v < 280) code(v - 256, 7);
        else code(0xc0 + v - 280, 8);
    }
    void match(std::uint32_t length, std::uint32_t back) {
        static constexpr std::array<std::uint16_t, 29> kLengths{3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        const auto l = static_cast<std::uint32_t>(std::ranges::upper_bound(kLengths, length) - kLengths.begin() - 1);
        literal(257 + l);
        bits(length - kLengths[l], l < 8 || l == 28 ? 0 : (l - 4) / 4);
        std::uint32_t d = back - 1, more = 0;
        if (d >= 4) more = static_cast<std::uint32_t>(std::bit_width(d)) - 2, d = 2 * more + (d >> more);
        code(d, 5);
        bits((back - 1) & ((1u << more) - 1), more);
    }
};

}  // namespace

std::vector<std::byte> png(const display::Seen& seen) {
    std::vector<std::byte> rows;
    rows.reserve((std::size_t{seen.width} * 3 + 1) * seen.height);
    for (std::uint32_t y = 0; y < seen.height; ++y) {
        rows.push_back(std::byte{0});    // as they are, by no filter
        for (const auto p : std::span(seen.pixels).subspan(std::size_t{y} * seen.width, seen.width))
            for (const int shift : {16, 8, 0}) rows.push_back(static_cast<std::byte>(p >> shift));
    }
    std::uint32_t a = 1, b = 0;
    for (const auto byte : rows) a = (a + std::to_integer<std::uint32_t>(byte)) % 65521, b = (b + a) % 65521;
    std::vector<std::byte> stream{std::byte{0x78}, std::byte{0x01}};
    const Deflate packed{rows};
    stream.insert(stream.end(), packed.out.begin(), packed.out.end());
    put32(stream, b << 16 | a);

    std::vector<std::byte> out, head;
    for (const int c : {137, 80, 78, 71, 13, 10, 26, 10}) out.push_back(static_cast<std::byte>(c));
    put32(head, seen.width), put32(head, seen.height);
    for (const int c : {8, 2, 0, 0, 0}) head.push_back(static_cast<std::byte>(c));    // eight bits, red, green and blue
    chunk(out, "IHDR", head), chunk(out, "IDAT", stream), chunk(out, "IEND", {});
    return out;
}

}  // namespace osal
