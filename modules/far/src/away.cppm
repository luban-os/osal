// osal.far.away: displays that are another device's. To whoever serves the program they are displays as any (openhal §6); what is asked of
// them goes over a stream as a program's surfaces (opensal §10), and what a person does there comes back by it. It stands
// where the program runs, and is the counterpart of `server`: what that one makes of openhal's words is made opensal's again.
export module osal.far.away;

import std;
export import osal.far.line;
export import osal.stage;

export namespace osal::far {

// The displays at the other end of this stream. Raising them waits for the first word from there, at most so long.
Raise away(std::shared_ptr<Way> way, std::chrono::nanoseconds most = std::chrono::seconds{10});

}  // namespace osal::far

module :private;

import openhal.display.provider;
import openhal.far.bell;
import openhal.far.pace;
import openhal.far.picture;
import openhal.link.talk;
import opensal.keys;

namespace osal::far {
namespace {

using openhal::far::Bell, openhal::far::Compares, openhal::far::Pace, openhal::far::Picture, openhal::far::Rect;
using openhal::input::Event;
using openhal::link::now;
using provider::Gone;
namespace ev = openhal::input::ev;
namespace part = opensal::part;
namespace is = opensal::is;
namespace keys = opensal::keys;
namespace surface = opensal::surface;
using surface::Does;

constexpr std::uint32_t kKeyboard = 1, kPointer = 2, kTouch = 3, kPen = 4;    // devices
constexpr std::uint64_t kSecond = 1'000'000'000;
constexpr auto          kAsks = is::maximised | is::whole_screen | is::put_away;

struct Shown {                                                  // a display that was asked for
    std::uint32_t                         number { 0 };         // as a surface there
    bool                                  there { false };
    surface::State                        told;                 // as it was last said to be
    std::string                           title;
    surface::Limits                       limits;
    Picture                               kept;                 // what is there
    bool                                  whole { true };       // nothing is, of the size it has
    std::optional<display::Picture>       waits;                // one that could not go yet
    std::vector<Rect>                     changed;              // and what of it
    std::uint64_t                         frame { 0 };          // its number, for whoever drew it
    std::optional<std::uint64_t>          answers;              // when the next may be drawn; none: no frame is without its answer
    std::uint64_t                         turn { 0 };           // of the screen's pictures there, which the last one is
};

class Away final : public display::Backend {
public:
    Away(std::shared_ptr<Way> way) : line_{std::move(way), [this] { bell_.ring(); }} {}

    // The first word of the other side: what a person has there, or why there is nothing.
    std::expected<void, std::string> meets(std::chrono::nanoseconds most) {
        for (const auto until = now() + static_cast<std::uint64_t>(most.count()); now() < until;) {
            if (auto first = line_.next()) {
                if (const auto* refused = std::get_if<provider::Refused>(&first->message)) return std::unexpected(refused->reasons.empty() ? std::string{"the other device refuses"} : refused->reasons.front());
                const auto* hello = std::get_if<provider::Hello>(&first->message);
                if (!hello || !std::ranges::contains(hello->interfaces, opensal::kInterface)) return std::unexpected("the other device shows no windows, or those of another version");
                if (!std::ranges::contains(hello->parts, part::far)) return std::unexpected("the other device shows no program of another one");
                return hello_ = *hello, std::expected<void, std::string>{};
            }
            if (line_.over()) return std::unexpected(line_.why().empty() ? "the other device is gone" : line_.why());
            bell_.wait(until);
        }
        return std::unexpected("the other device says nothing");
    }

    std::vector<std::string> parts() const override {
        std::vector<std::string> all{std::string(display::part::hosted), std::string(display::part::pointers), std::string(input::part::input), std::string(input::part::layout)};
        for (const auto& [theirs, ours] : {std::pair{part::text, display::part::text}, {part::clipboard, display::part::exchange}, {part::drop, display::part::drop}, {part::pick, display::part::pick}})
            if (does(theirs)) all.emplace_back(ours);
        all.emplace_back(provider::kFar);
        return all;
    }
    bool copies() const override { return true; }

    void begin(display::Talk& talk) override {
        talk_ = &talk;
        const auto device = [](std::string_view name) { return openhal::Device{.kind = openhal::Kind::Input, .id = std::string(name), .name = std::string(name)}; };
        const auto across = [](std::uint32_t code, std::uint32_t most = input::kAxisMost) { return std::array<std::uint32_t, 3>{code, 0, most}; };
        const auto axes = [](std::initializer_list<std::array<std::uint32_t, 3>> all) { return all | std::views::join | std::ranges::to<std::vector<std::uint32_t>>(); };
        const auto signed_axis = [](std::uint32_t code, std::int32_t most) { return std::array<std::uint32_t, 3>{code, static_cast<std::uint32_t>(-most), static_cast<std::uint32_t>(most)}; };
        talk.there(kKeyboard, device("keyboard"), input::Capabilities{.device = kKeyboard, .kinds = input::kind::keyboard});
        talk.there(kPointer, device("pointer"), input::Capabilities{.device = kPointer, .kinds = input::kind::pointer, .axes = axes({across(ev::abs_x), across(ev::abs_y)})});
        if (does(part::touch))
            talk.there(kTouch, device("fingers"), input::Capabilities{.device = kTouch, .kinds = input::kind::touch, .axes = axes({across(ev::abs_slot, 63), across(ev::abs_tracking, 65535), across(ev::abs_touch_x), across(ev::abs_touch_y), across(ev::abs_touch_pressure, 65535)})});
        if (does(part::pen))
            talk.there(kPen, device("pen"), input::Capabilities{.device = kPen, .kinds = input::kind::pen, .axes = axes({across(ev::abs_x), across(ev::abs_y), across(ev::abs_pressure, 65535), signed_axis(ev::abs_tilt_x, 90), signed_axis(ev::abs_tilt_y, 90)})});
    }

    // ── what is asked of the displays ───────────────────────────────

    void frame(std::uint32_t d, std::uint64_t number, display::Picture picture, std::vector<Rect> changed) override {
        auto* const s = at(d);
        if (!s) return;
        s->frame = number, s->changed = std::move(changed), s->waits = std::move(picture);
        goes(d, *s);
    }
    void pointer(const display::Pointer& p, std::optional<display::Picture> picture) override {
        auto* const s = at(p.display);
        if (!s) return;
        surface::Cursor c{.surface = s->number, .name = p.name.empty() ? "none" : p.name};
        if (picture) c.memory = 1, c.width = p.width, c.height = p.height, c.hot_x = p.hot_x, c.hot_y = p.hot_y;
        line_.say(Carried{std::move(c), pixels(picture)});
    }
    void set(const display::Set& set, std::optional<display::Picture> icon) override {
        auto* const s = at(set.display);
        if (!s) return;
        if (std::exchange(s->title, set.title) != set.title) line_.say(surface::Title{s->number, set.title});
        const surface::Limits limits{s->number, logical(*s, set.least_width), logical(*s, set.least_height), logical(*s, set.most_width), logical(*s, set.most_height)};
        const auto as_told = [](const surface::Limits& l) { return std::tuple{l.least_width, l.least_height, l.most_width, l.most_height}; };
        if (as_told(std::exchange(s->limits, limits)) != as_told(limits)) line_.say(limits);
        if (set.width && set.height) line_.say(surface::Resize{s->number, logical(*s, set.width), logical(*s, set.height)});
        if (icon) line_.say(Carried{surface::Icon{s->number, 1, 0, set.icon_side}, pixels(icon)});
        become(*s, set.flags);
    }
    void told(const display::Message& message) override {
        std::visit([&](const auto& m) { asks(m); }, message);
    }

    // ── what comes from there ───────────────────────────────────────

    void wait() override {
        bell_.wait(due());
        while (auto taken = line_.taken()) pace_.is_long(taken->counted, taken->bytes);
        while (auto carried = line_.next()) std::visit([&](const auto& m) { hear(m, carried->content); }, carried->message);
        if (line_.over()) return ends(line_.why().empty() ? "the other device is not reached any more" : line_.why());
        for (auto& [d, s] : all_) goes(d, s);
        // An answer that is due lets the next be drawn, which goes at once.
        const auto at = now();
        for (auto& [d, s] : all_)
            if (s.answers && *s.answers <= at && !s.waits && pace_.may()) s.answers.reset(), talk_->say(display::Shown{d, s.frame, at + pace_.answers_in()});
    }
    void wake() override { bell_.ring(); }
    // Nobody is shown here any more, by their own will: the other side is told, or it would wait for this one.
    void leaves() {
        if (ended_ || line_.over()) return;
        line_.say(provider::Ended{"the program is shown there no more"});
        line_.finish(std::chrono::seconds{1});
    }

private:
    bool does(std::string_view what) const { return std::ranges::contains(hello_.parts, what); }
    Shown* at(std::uint32_t d) {
        const auto found = all_.find(d);
        return found == all_.end() ? nullptr : &found->second;
    }
    static std::uint32_t logical(const Shown& s, std::uint32_t device) { return device ? opensal::logical_of(device, s.told.density) : 0; }
    static std::uint32_t logical_at(const Shown& s, std::uint32_t device) {    // two's complement
        return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(static_cast<double>(static_cast<std::int32_t>(device)) * opensal::kDensity / s.told.density)));
    }
    static std::uint64_t lasts(const Shown& s) { return s.told.refresh ? kSecond * 1000 / s.told.refresh : kSecond / 60; }

    static std::vector<std::byte> pixels(const std::optional<display::Picture>& picture) {
        std::vector<std::byte> out(picture ? std::size_t{picture->width} * picture->height * 4 : 0);
        for (std::uint32_t y = 0; picture && y < picture->height; ++y) {
            std::vector<std::uint32_t> row(picture->width);
            if (!picture->row(0, static_cast<std::int32_t>(y), row)) throw link::Misfit{"a memory is shorter than was said"};
            std::ranges::copy(std::as_bytes(std::span(row)), out.begin() + static_cast<std::ptrdiff_t>(y * row.size() * 4));
        }
        return out;
    }

    // The end of the conversation with whoever is shown here.
    void ends(std::string why) {
        if (!std::exchange(ended_, true)) talk_->say(provider::Ended{std::move(why)});
    }

    std::optional<std::uint64_t> due() const {
        std::optional<std::uint64_t> at;
        for (const auto& [d, s] : all_)
            if (s.answers && pace_.may() && !s.waits) at = std::min(at.value_or(*s.answers), *s.answers);
        return at;
    }

    // A frame that waits goes, where there is room for it: what of it is other than in the picture that is there.
    void goes(std::uint32_t d, Shown& s) {
        if (!s.waits || !pace_.may()) return;
        const auto picture = *std::exchange(s.waits, std::nullopt);
        const auto at = now();
        // The surface has another size by now, or the frame shows nothing new: it has its answer, and nothing goes.
        if (picture.width != s.told.wide || picture.height != s.told.high) return talk_->say(display::Shown{d, s.frame, 0});
        if (s.kept.width != picture.width || s.kept.height != picture.height) s.kept.sized(picture.width, picture.height), s.whole = true;
        const Rect all{0, 0, static_cast<std::int32_t>(picture.width), static_cast<std::int32_t>(picture.height)};
        const auto rows = [&](std::int32_t x, std::int32_t y, std::span<std::uint32_t> into) { return picture.row(x, y, into); };
        auto other = compares_.other(s.kept, s.whole ? std::span(&all, 1) : std::span<const Rect>(s.changed), rows);
        if (!other) throw link::Misfit{"a memory is shorter than was said"};
        // One for each picture of the screen: the next is drawn while this one's lasts.
        s.answers = s.turn = std::max(at, s.turn + lasts(s));
        if (std::exchange(s.whole, false)) other->shifts.clear(), other->changed = {all};
        else if (other->shifts.empty() && other->changed.empty()) return;
        // One that only moved has something to say that it changed.
        if (other->changed.empty()) other->changed.push_back({0, 0, 1, 1});
        const auto u = [](std::int32_t v) { return static_cast<std::uint32_t>(v); };
        for (const auto& by : other->shifts) line_.say(surface::Shifted{s.number, u(by.from.x), u(by.from.y), u(by.from.width), u(by.from.height), u(by.x), u(by.y)});
        surface::Frame f{.surface = s.number, .number = ++frames_, .size = s.told.size, .memory = 1, .stride = picture.width * 4, .width = picture.width, .height = picture.height};
        if (other->changed != std::vector{all})
            for (const auto& r : other->changed) f.changed.append_range(std::array{u(r.x), u(r.y), u(r.width), u(r.height)});
        pace_.lasts(lasts(s)), pace_.goes(frames_, at), whose_[frames_] = s.number;
        line_.say(Carried{std::move(f), pixels_of(s.kept, other->changed)}, frames_);
    }

    void become(Shown& s, std::uint32_t flags) {
        using surface::As;
        const auto stands = s.told.flags & kAsks, wants = flags & kAsks;
        const auto as = [&](As how) { line_.say(surface::Become{s.number, how, act_}); };
        if (wants != stands) {
            if (wants & is::put_away) return as(As::put_away);
            if (wants & is::whole_screen && !(stands & is::whole_screen)) as(As::whole_screen);
            else if (wants & is::maximised && !(stands & is::maximised)) as(As::maximised);
            else if (!(wants & (is::whole_screen | is::maximised)) && stands & (is::whole_screen | is::maximised)) as(As::placed);
        }
        if (flags & display::is::before_others) as(As::before_others);
    }

    template <class M> void asks(const M&) {}
    void asks(const display::Open& o) {
        const auto number = o.display - display::kAskedFor;
        auto&      s = all_[o.display] = Shown{.number = number, .title = o.title};
        s.told.density = opensal::kDensity;
        const auto* const of = at(o.of);
        if (!display::beside(o.as)) {
            line_.say(surface::Open{.surface = number, .of = of ? of->number : 0, .modal = o.as == display::As::modal, .bordered = o.framed, .title = o.title, .width = o.width, .height = o.height});
            return;
        }
        if (!of) return void(talk_->say(Gone{o.display, "the one it is of is not there"}));
        const auto takes = o.as == display::As::menu ? surface::Takes::keys : o.as == display::As::list ? surface::Takes::pointer : surface::Takes::nothing;
        line_.say(surface::Pop{.surface = number, .of = of->number, .x = logical_at(*of, o.x), .y = logical_at(*of, o.y), .takes = takes, .width = o.width, .height = o.height});
    }
    void asks(const display::Shut& m) {
        if (const auto* const s = at(m.display)) line_.say(surface::Shut{s->number}), goes_away(m.display, "it was shut");
    }
    // One goes, and what is of it with it. Only the display itself is said to be gone: whoever has it knows the rest.
    void goes_away(std::uint32_t d, std::string_view why) {
        for (auto it = whose_.begin(); it != whose_.end();) it = it->second == d - display::kAskedFor ? (pace_.forgets(it->first), whose_.erase(it)) : std::next(it);
        all_.erase(d);
        if (over_ == d) over_ = 0, talk_->over(kPointer, 0, now());
        talk_->say(Gone{d, std::string(why)});
    }
    void asks(const display::Areas& a) {
        const auto* const s = at(a.display);
        if (!s) return;
        surface::Areas areas{s->number, a.areas};
        for (std::size_t i = 0; i < areas.areas.size(); ++i)
            if (i % 5 != 0) areas.areas[i] = logical_at(*s, areas.areas[i]);
        line_.say(std::move(areas));
    }
    void asks(const display::Menu& m) {
        if (const auto* const s = at(m.display)) line_.say(surface::Menu{s->number, logical_at(*s, m.x), logical_at(*s, m.y), act_});
    }
    void asks(const display::Hold& h) {
        if (const auto* const s = at(h.display)) line_.say(surface::Hold{s->number, h.pointer, h.keys, act_});
    }
    void asks(const display::Typing& t) {
        const auto* const s = at(t.display);
        if (s && does(part::text)) line_.say(surface::Typing{s->number, t.wanted, logical_at(*s, t.x), logical_at(*s, t.y), logical(*s, t.width), logical(*s, t.height), static_cast<surface::Purpose>(t.purpose)});
    }
    void asks(const display::Offer& o) {
        auto types = o.types;
        std::erase(types, std::string(surface::kFiles));    // names of this device, which lead nowhere there
        line_.say(surface::Offer{.place = surface::Place::clipboard, .number = o.number, .act = act_, .types = std::move(types)});
    }
    void asks(const display::Ask& a) {
        // What pastes is what a person pressed last to do so; where that is long past, whatever they pressed last.
        line_.say(surface::Ask{a.number, a.type, now() - pasted_at_ < 5 * kSecond ? pastes_ : act_});
    }

    // They choose among the files that are there.
    void asks(const display::Pick& p) {
        const auto* const s = at(p.display);
        if (!s || !does(part::pick)) return display::say_files(*talk_, p.number, {});
        picked_[surface::kPicked | p.number] = p.number;
        line_.say(surface::Pick{.number = surface::kPicked | p.number, .surface = s->number, .act = act_, .what = static_cast<surface::What>(p.what), .title = p.title, .name = p.name, .endings = p.endings});
    }

    // ── what a person does there, as the devices of a display would say it ──

    template <class M> void hear(const M&, std::span<const std::byte>) {}
    void hear(const provider::Ended& e, std::span<const std::byte>) { ends(e.reason); }
    void hear(const Gone& g, std::span<const std::byte>) {
        if (const auto d = display::kAskedFor + g.number; at(d)) goes_away(d, g.reason);
    }
    void hear(const surface::State& state, std::span<const std::byte>) {
        const auto  d = display::kAskedFor + state.surface;
        auto* const s = at(d);
        if (!s || state.wide == 0 || state.high == 0 || state.wide > 16384 || state.high > 16384 || state.density == 0) return;
        const auto before = std::exchange(s->told, state);
        const auto mode = display::Mode{state.wide, state.high, state.refresh}.packed();
        const display::Display how{.display = d, .origin = display::Origin::hosted, .density = state.density, .mode = mode, .modes = {mode}};
        if (!std::exchange(s->there, true)) talk_->there(d, openhal::Device{.kind = openhal::Kind::Display, .id = std::format("away-{}", state.surface), .name = "a display of another device"}, how);
        else if (std::tuple{before.wide, before.high, before.density, before.refresh} != std::tuple{state.wide, state.high, state.density, state.refresh}) talk_->say(how);
        if (before.wide != state.wide || before.high != state.high || before.size != state.size) s->whole = true;
        // Nothing is answered for what nobody sees, and nothing is waited for.
        if (!(state.flags & is::seen))
            for (auto it = whose_.begin(); it != whose_.end();) it = it->second == state.surface ? (pace_.forgets(it->first), whose_.erase(it)) : std::next(it);
        constexpr auto kSame = is::typed_to | is::seen | kAsks;
        talk_->say(display::State{.display = d, .flags = state.flags & kSame});
    }
    void hear(const surface::Shown& shown, std::span<const std::byte>) {
        pace_.arrives(shown.number, now());
        const auto until = whose_.find(shown.number);
        if (until == whose_.end()) return;
        for (auto it = whose_.begin(); it != whose_.end() && it->first <= shown.number;) it = it->second == shown.surface ? whose_.erase(it) : std::next(it);
    }
    void hear(const surface::Asked& a, std::span<const std::byte>) {
        // Whether it answers is seen here, where it is (3.7).
        line_.say(surface::Stay{a.surface});
        if (const auto d = display::kAskedFor + a.surface; at(d)) talk_->say(display::Asked{d});
    }

    void hear(const surface::Key& k, std::span<const std::byte>) {
        if (!at(display::kAskedFor + k.surface)) return;
        pressed(k.act);
        if (k.act && k.press == surface::Press::down && keys::pastes(k.symbol, k.modifiers)) pastes_ = k.act, pasted_at_ = now();
        // Whoever hears this makes the symbol of the place anew, by a keyboard of their own: it is told what differs from what they would make.
        const auto value = static_cast<std::int32_t>(k.press);
        for (const auto& [lock, code] : {std::pair{opensal::mod::caps, 58u}, {opensal::mod::num, 69u}})
            if (k.code != code && (k.modifiers & lock) != (keyboard_.modifiers() & lock)) strikes(code, 1), strikes(code, 0);
        prints(k);
        strikes(k.code, value);
    }
    void strikes(std::uint32_t code, std::int32_t value) {
        keyboard_.strikes(code, value);
        talk_->report(kKeyboard, now(), std::array{Event{ev::key, static_cast<std::uint16_t>(code), value}});
    }
    void prints(const surface::Key& k) {
        const auto print = [&](std::uint32_t code, std::uint32_t level, char32_t c) {
            input::Layout layout{.name = "away", .first = false, .keys = {Event{static_cast<std::uint16_t>(code), static_cast<std::uint16_t>(level), static_cast<std::int32_t>(c)}.packed()}};
            // The first that is told is in the place of all: so what is printed in the United States is told first.
            if (!std::exchange(printed_, true)) {
                input::Layout all{.name = "away", .first = true};
                for (std::uint32_t at = 1; at < 128; ++at)
                    for (const auto& [l, m] : {std::pair{0u, 0u}, {1u, opensal::mod::shift}})
                        if (const auto it = keys::Layout{}.symbol(at, m); keys::character_of(it) && it < 0xff00) all.keys.push_back(Event{static_cast<std::uint16_t>(at), static_cast<std::uint16_t>(l), static_cast<std::int32_t>(keys::character_of(it))}.packed());
                keyboard_.hear(all), talk_->say(all);
            }
            keyboard_.hear(layout), talk_->say(layout);
        };
        auto       would = keyboard_;
        const auto made = would.strikes(k.code, static_cast<std::int32_t>(k.press));
        if (made.symbol == k.symbol || k.symbol == 0) return;
        if (k.symbol == keys::sym::altgr) return print(57, 2, U' ');    // there is a third level, and so the key is this one
        const auto c = keys::character_of(k.symbol);
        if (c == 0 || (k.symbol >= 0xff00 && k.symbol < 0x01000000)) return;
        const bool above = (k.modifiers & opensal::mod::altgr) != 0, shift = (k.modifiers & opensal::mod::shift) != 0;
        // Of a letter the two cases go together: with Caps in effect it is not known which of the two it is.
        const auto low = lower(c);
        if (low != c || upper(c) != c) return print(k.code, above ? 2 : 0, low), print(k.code, above ? 3 : 1, upper(c));
        print(k.code, (above ? 2u : 0u) + (shift ? 1u : 0u), c);
    }
    static char32_t lower(char32_t c) {
        if ((c >= U'A' && c <= U'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7) || (c >= 0x410 && c <= 0x42f) || (c >= 0x391 && c <= 0x3a9)) return c + 32;
        return c >= 0x400 && c <= 0x40f ? c + 80 : c;
    }
    static char32_t upper(char32_t c) {
        if ((c >= U'a' && c <= U'z') || (c >= 0xe0 && c <= 0xfe && c != 0xf7) || (c >= 0x430 && c <= 0x44f) || (c >= 0x3b1 && c <= 0x3c9 && c != 0x3c2)) return c - 32;
        return c >= 0x450 && c <= 0x45f ? c - 80 : c;
    }

    void pressed(std::uint64_t act) {
        if (act) act_ = act;
    }
    // Where it is upon the display, from 0 to 32767.
    static std::int32_t across(const Shown& s, std::uint32_t fine, std::uint32_t size) {
        const auto device = opensal::logical(fine) * s.told.density / opensal::kDensity;
        return static_cast<std::int32_t>(std::lround(std::clamp(device, 0., std::max(size - 1., 1.)) * input::kAxisMost / std::max(size - 1., 1.)));
    }
    std::vector<Event> place(const Shown& s, std::uint32_t x, std::uint32_t y) const { return {{ev::abs, ev::abs_x, across(s, x, s.told.wide)}, {ev::abs, ev::abs_y, across(s, y, s.told.high)}}; }
    void comes_to(std::uint32_t d) {
        if (std::exchange(over_, d) != d) lies_.clear(), talk_->over(kPointer, d, now());
    }
    // The same, where it was at another place before: one that is pressed did not move.
    std::vector<Event> moved_to(const Shown& s, std::uint32_t x, std::uint32_t y) {
        auto at = place(s, x, y);
        return std::exchange(lies_, at) == at ? std::vector<Event>{} : at;
    }
    void hear(const surface::Pointer& p, std::span<const std::byte>) {
        const auto        d = display::kAskedFor + p.surface;
        const auto* const s = at(d);
        if (!s) return;
        pressed(p.act);
        if (p.does == Does::leaves) {
            if (over_ == d) comes_to(0);
            return;
        }
        comes_to(d);
        auto events = moved_to(*s, p.x, p.y);
        if (p.does == Does::presses || p.does == Does::lets_go) events.push_back({ev::key, static_cast<std::uint16_t>(p.button), p.does == Does::presses});
        talk_->report(kPointer, now(), events);
    }
    void hear(const surface::Wheel& w, std::span<const std::byte>) {
        const auto        d = display::kAskedFor + w.surface;
        const auto* const s = at(d);
        if (!s) return;
        comes_to(d);
        auto events = moved_to(*s, w.x, w.y);
        if (w.right) events.push_back({ev::rel, ev::rel_hwheel_hi, static_cast<std::int32_t>(w.right)});
        if (w.down) events.push_back({ev::rel, ev::rel_wheel_hi, -static_cast<std::int32_t>(w.down)});    // up is away from the person there
        talk_->report(kPointer, now(), events);
    }
    // How far it would have gone, in the display's pixels; what is less than one is kept for the next.
    void hear(const surface::Moved& m, std::span<const std::byte>) {
        const auto* const s = at(display::kAskedFor + m.surface);
        if (!s) return;
        const auto whole = [&](double& left, std::uint32_t fine) {
            left += opensal::logical(fine) * s->told.density / opensal::kDensity;
            const auto n = std::trunc(left);
            return left -= n, static_cast<std::int32_t>(n);
        };
        const Event right{ev::rel, ev::rel_x, whole(right_, m.right)}, down{ev::rel, ev::rel_y, whole(down_, m.down)};
        if (right.value || down.value) talk_->report(kPointer, now(), std::array{right, down});
    }
    void hear(const surface::Touch& t, std::span<const std::byte>) {
        const auto        d = display::kAskedFor + t.surface;
        const auto* const s = at(d);
        if (!s || t.finger > 63) return;
        pressed(t.act);
        talk_->over(kTouch, d, now());
        const bool down = t.does != Does::lets_go && t.does != Does::leaves;
        std::vector<Event> events{{ev::abs, ev::abs_slot, static_cast<std::int32_t>(t.finger)}, {ev::abs, ev::abs_touch_x, across(*s, t.x, s->told.wide)}, {ev::abs, ev::abs_touch_y, across(*s, t.y, s->told.high)},
                                  {ev::abs, ev::abs_touch_pressure, static_cast<std::int32_t>(std::min(t.pressure, 65535u))}, {ev::abs, ev::abs_tracking, down ? static_cast<std::int32_t>(t.finger) : -1}};
        talk_->report(kTouch, now(), events);
    }
    void hear(const surface::Pen& p, std::span<const std::byte>) {
        const auto        d = display::kAskedFor + p.surface;
        const auto* const s = at(d);
        if (!s) return;
        pressed(p.act);
        talk_->over(kPen, d, now());
        auto       events = place(*s, p.x, p.y);
        const auto near = p.does != Does::leaves;
        const auto bit = [&](std::uint16_t code, std::uint32_t flag) { events.push_back({ev::key, code, (p.flags & flag) != 0}); };
        events.append_range(std::array{Event{ev::abs, ev::abs_pressure, static_cast<std::int32_t>(std::min(p.pressure, 65535u))}, Event{ev::abs, ev::abs_tilt_x, static_cast<std::int32_t>(p.tilt_x)},
                                       Event{ev::abs, ev::abs_tilt_y, static_cast<std::int32_t>(p.tilt_y)}, Event{ev::key, p.flags & opensal::surface::pen::eraser ? ev::eraser : ev::pen, near}});
        bit(ev::touch, opensal::surface::pen::touches), bit(ev::stylus, opensal::surface::pen::button), bit(ev::stylus2, opensal::surface::pen::second);
        talk_->report(kPen, now(), events);
    }
    void hear(const surface::Text& t, std::span<const std::byte>) { talk_->say(display::Text{display::kAskedFor + t.surface, t.typed, t.text, t.begin, t.end}); }
    void hear(const surface::Looks& l, std::span<const std::byte>) { talk_->say(display::Looks{static_cast<display::Known>(l.dark), static_cast<display::Known>(l.still)}); }

    // ── what passes between programs ────────────────────────────────

    void hear(const surface::Offer& o, std::span<const std::byte>) {
        if (o.place == surface::Place::clipboard) return talk_->say(display::Offer{.place = display::Place::clipboard, .number = o.number, .types = o.types});
        const auto        d = display::kAskedFor + o.surface;
        const auto* const s = at(d);
        if (!s) return;
        const auto device = [&](std::uint32_t fine) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(opensal::logical(fine) * s->told.density / opensal::kDensity))); };
        talk_->say(display::Offer{.place = display::Place::over, .number = o.number, .display = d, .x = device(o.x), .y = device(o.y), .dropped = o.dropped, .types = o.types});
    }
    // Somebody there pastes what the program offered.
    void hear(const surface::Ask& a, std::span<const std::byte>) {
        auto       what = talk_->ask(a.number, a.type, std::chrono::seconds{2});
        const bool there = what && what->size() <= kMostContent;
        const auto bytes = there ? what->size() : 0;
        line_.say(Carried{surface::Give{a.number, a.type, there, bytes}, there ? *std::move(what) : std::vector<std::byte>{}});
    }
    void hear(const surface::Give& g, std::span<const std::byte> what) { display::say_bytes(*talk_, g.number, g.type, g.there ? std::optional(what) : std::nullopt); }
    // It is made a file here, and is one for as long as somebody has it open.
    void hear(const surface::File& f, std::span<const std::byte> what) {
        std::error_code ignored;
        const auto      name = f.name.substr(f.name.find_last_of("/\\") + 1);
        if (!name.empty() && name != "." && name != ".." && !name.contains('\0')) {
            static std::atomic<int> made{0};
            const auto in = std::filesystem::temp_directory_path(ignored) / std::format("osal-away-{}-{}", now(), ++made);
            if (std::filesystem::create_directory(in, ignored)) {
                const auto path = in / std::filesystem::path{std::u8string{name.begin(), name.end()}};
                std::ofstream{path, std::ios::binary}.write(reinterpret_cast<const char*>(what.data()), static_cast<std::streamsize>(what.size()));
                given_.push_back(path);
            }
        }
        if (f.more) return;
        const auto picked = picked_.extract(f.number);
        display::say_files(*talk_, picked ? picked.mapped() : f.number, given_);
        for (const auto& path : std::exchange(given_, {})) std::filesystem::remove_all(path.parent_path(), ignored);
    }

    Bell                                   bell_;
    display::Talk*                         talk_ { nullptr };
    provider::Hello                        hello_;
    std::map<std::uint32_t, Shown>         all_;            // by the number of the display
    std::map<std::uint64_t, std::uint32_t> whose_;          // the frames under way, and of which surface
    std::uint64_t                          frames_ { 0 };
    Pace                                   pace_;
    Compares                               compares_;
    keys::Keyboard                         keyboard_;       // as whoever hears of the keys has it
    bool                                   printed_ { false }, ended_ { false };
    std::uint32_t                          over_ { 0 };     // the display the pointer is upon
    std::vector<Event>                     lies_;           // and where
    double                                 right_ { 0 }, down_ { 0 };
    std::uint64_t                          act_ { 0 }, pastes_ { 0 }, pasted_at_ { 0 };
    std::map<std::uint64_t, std::uint64_t> picked_;                  // by the number said there, that of who asked
    std::vector<std::filesystem::path>     given_;
    Line                                   line_;           // last: its threads are gone before the rest
};

// The displays and whoever serves them, as long as somebody is shown there.
class Lent final : public Stage {
public:
    Lent(std::unique_ptr<Stage> of, std::shared_ptr<void> with) : with_{std::move(with)}, of_{std::move(of)} {}
    std::vector<std::string> parts() const override { return of_->parts(); }
    std::uint64_t memory_unit() const override { return of_->memory_unit(); }
    bool say(const display::Message& message, std::span<const link::Held> handles) override { return of_->say(message, handles); }
    std::optional<display::Message> hear(std::vector<link::Held>& handles) override { return of_->hear(handles); }
    bool over() const override { return of_->over(); }

private:
    std::shared_ptr<void>  with_;
    std::unique_ptr<Stage> of_;                                 // it goes first, by which the other knows
};

}  // namespace

Raise away(std::shared_ptr<Way> way, std::chrono::nanoseconds most) {
    return [way = std::move(way), most](std::function<void()> woken) -> std::expected<std::unique_ptr<Stage>, std::string> {
        auto displays = std::make_unique<Away>(way);
        if (auto met = displays->meets(most); !met) return std::unexpected(met.error());
        auto ends = link::End::pair();
        if (!ends) return std::unexpected(ends.error());
        auto serves = std::make_shared<std::jthread>([displays = std::move(displays), end = std::move(ends->second)]() mutable { display::serve(std::move(end), *displays), displays->leaves(); });
        return provided_by({std::move(ends->first), nullptr})(std::move(woken)).transform([&](std::unique_ptr<Stage> stage) -> std::unique_ptr<Stage> { return std::make_unique<Lent>(std::move(stage), serves); });
    };
}

}  // namespace osal::far
