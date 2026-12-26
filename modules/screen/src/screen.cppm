// osal.screen: one screen for all the surfaces of a program, where there is no other system beneath that has windows: a machine's
// monitor. It is a provider of displays that are asked for (openhal §6.7), to osal.server as any other, and draws them all upon
// one display that it takes (§6.5). A window has the whole of it; what belongs to a window lies upon that.
export module osal.screen;

import std;
export import osal.stage;

export namespace osal {

// Upon the first display of what this raises.
Raise upon_one(Raise monitors);
// As what it raises can: a display for each surface where those are lent, and otherwise all upon the one there is.
Raise as_it_can(Raise displays);

}  // namespace osal

module :private;

import openhal.link.talk;
import opensal;
import opensal.keys;
import osal.pointers;

namespace osal {

using link::now;
using namespace openhal::display;
using openhal::input::Event;
using provider::Gone;
namespace ev = openhal::input::ev;
namespace dis = openhal::display::is;
namespace keys = opensal::keys;

namespace {

constexpr std::uint32_t kOwn = 1u << 31;                       // the first of this side's own memories; what is above gives lower ones
constexpr std::uint32_t kPointer = 0x7fff'fff0, kFingers = kPointer + 1;    // the devices that are told of above
constexpr std::uint32_t kEdge = 0xff80868b, kNothing = 0xff000000;

Rect meet(const Rect& a, const Rect& b) {
    const auto x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    return {x, y, std::max(0, std::min(a.x + a.width, b.x + b.width) - x), std::max(0, std::min(a.y + a.height, b.y + b.height) - y)};
}
bool none(const Rect& r) { return r.width <= 0 || r.height <= 0; }

struct Shape {
    std::uint32_t display { 0 }, of { 0 }, flags { 0 };
    As            as { As::window };
    bool          framed { true }, wants_text { false }, holds { false };
    Rect          at;                                          // upon the screen
    std::uint32_t logical_width { 0 }, logical_height { 0 };   // as asked for
    std::optional<Frame>          frame;                       // the last there was
    std::shared_ptr<link::Shared> memory;                      // which its picture lies in
    std::optional<std::uint64_t>  waits;                       // and its number, until a person can see it
    Pointer       cursor { .name = "default" };
    Rect around() const { return framed && as != As::window ? Rect{at.x - 1, at.y - 1, at.width + 2, at.height + 2} : at; }
    bool has(std::int32_t x, std::int32_t y) const { return x >= at.x && y >= at.y && x < at.x + at.width && y < at.y + at.height; }
};

class Screen final : public Stage {
public:
    explicit Screen(std::unique_ptr<Stage> below) : below_{std::move(below)}, names_{has(part::pointers)} {}

    // Waits for the display, for so long.
    std::expected<void, std::string> meet_screen(const std::function<void()>& wait, std::uint64_t until) {
        if (!has(part::display) || !has(input::part::input)) return std::unexpected("the displays' provider has no display to take, or no input");
        while (screen_.display == 0) {
            if (now() > until || below_->over()) return std::unexpected("there is no monitor here");
            listen();
            if (screen_.display == 0) wait();
        }
        return {};
    }

    std::vector<std::string> parts() const override {
        std::vector<std::string> all;
        for (const auto p : {part::hosted, part::pointers, part::text, input::part::input, input::part::layout}) all.emplace_back(p);
        return all;
    }
    std::uint64_t memory_unit() const override { return below_->memory_unit(); }
    bool over() const override { return below_->over() && out_.empty(); }

    bool say(const display::Message& message, std::span<const link::Held> handles) override {
        std::visit([&]<class M>(const M& m) {
            if constexpr (requires { take(m, handles); }) take(m, handles);
        }, message);
        compose();
        return !below_->over();
    }
    std::optional<display::Message> hear(std::vector<link::Held>&) override {
        listen();
        compose();
        if (out_.empty()) return std::nullopt;
        auto next = std::move(out_.front());
        out_.pop_front();
        return next;
    }

private:
    bool has(std::string_view part) const { return std::ranges::contains(below_->parts(), part); }
    void tell(display::Message m) { out_.push_back(std::move(m)); }
    Shape* at(std::uint32_t display) {
        const auto found = std::ranges::find(shapes_, display, &Shape::display);
        return found == shapes_.end() ? nullptr : &*found;
    }
    Rect whole() const { return {0, 0, width_, height_}; }
    std::int32_t pixels(std::uint32_t logical) const { return static_cast<std::int32_t>(std::max(1u, (logical * screen_.density + 60) / 120)); }

    // ── what is said above ──────────────────────────────────────────

    using Handles = std::span<const link::Held>;

    void take(const provider::Memory& m, Handles handles) {
        memories_.take(m, handles, link::Memories::Use::looks);
        below_->say(m, handles);
    }
    void take(const provider::Forget& f, Handles) {
        memories_.forget(f);
        below_->say(f);
    }

    void take(const Open& o, Handles) {
        Shape s{.display = o.display, .of = o.of, .as = o.as, .framed = o.framed, .logical_width = o.width, .logical_height = o.height};
        const auto* other = o.as == As::window ? nullptr : at(o.of);
        if (o.as != As::window && !other) return tell(Gone{o.display, "the one it is of is not there"});
        lay(s, other, {static_cast<std::int32_t>(o.x), static_cast<std::int32_t>(o.y)});
        shapes_.push_back(s);
        says(s);
        if (o.as != As::list && o.as != As::tip) type_to(o.display);
        damage(shapes_.back().around());
        refresh_flags();
        moves(x_, y_, now());    // what is beneath the pointer may be another
    }
    // Where it lies, and how large: a window is the screen.
    void lay(Shape& s, const Shape* other, std::pair<std::int32_t, std::int32_t> place) const {
        if (s.as == As::window) return void(s.at = whole());
        s.at.width = std::min(pixels(s.logical_width), width_), s.at.height = std::min(pixels(s.logical_height), height_);
        if (beside(s.as)) s.at.x = other->at.x + place.first, s.at.y = other->at.y + place.second;
        else s.at.x = other->at.x + (other->at.width - s.at.width) / 2, s.at.y = other->at.y + (other->at.height - s.at.height) / 2;
        s.at.x = std::max(0, std::min(s.at.x, width_ - s.at.width)), s.at.y = std::max(0, std::min(s.at.y, height_ - s.at.height));
    }
    void says(const Shape& s) {
        const Mode mode{static_cast<std::uint32_t>(s.at.width), static_cast<std::uint32_t>(s.at.height), Mode::of(screen_.mode).refresh};
        tell(Display{.display = s.display, .origin = Origin::hosted, .density = screen_.density, .mode = mode.packed(), .modes = {mode.packed()}});
    }
    // Who is seen, typed to and in front, told where it is other than it was.
    void refresh_flags() {
        for (auto& s : shapes_) {
            const bool away = (s.flags & dis::put_away) != 0;
            auto flags = s.flags & (dis::put_away | dis::whole_screen);
            if (!away) flags |= dis::seen;
            if (s.as == As::window) flags |= dis::maximised;
            if (s.display == typed_to_) flags |= dis::typed_to;
            if (std::exchange(s.flags, flags) == flags) continue;
            const auto place = [](std::int32_t v) { return static_cast<std::uint32_t>(v); };
            tell(State{s.display, flags, place(-s.at.x), place(-s.at.y), place(width_), place(height_)});
        }
    }

    void take(const Shut& shut, Handles) { goes(shut.display, "it was shut"); }
    void goes(std::uint32_t display, std::string_view why) {
        std::vector<std::uint32_t> with;
        for (const auto& s : shapes_)
            if (s.of == display) with.push_back(s.display);
        for (const auto d : with) goes(d, why);
        const auto* s = at(display);
        if (!s) return;
        const auto of = s->of;
        damage(s->around());
        if (over_ == display) leave(now());
        if (pressed_on_ == display) pressed_on_ = 0;
        std::erase_if(shapes_, [&](const Shape& each) { return each.display == display; });
        tell(Gone{display, std::string(why)});
        if (typed_to_ == display) typed_to_ = 0, type_to(of ? of : front());
        refresh_flags();
        moves(x_, y_, now());
    }
    std::uint32_t front() const {
        for (const auto& s : shapes_ | std::views::reverse)
            if (!beside(s.as) && !(s.flags & dis::put_away)) return s.display;
        return 0;
    }

    void take(const Frame& f, Handles) {
        auto* const s = at(f.display);
        if (!s) return;
        s->memory = memories_.at(f.memory);
        const bool other = !s->frame || s->frame->width != f.width || s->frame->height != f.height;
        s->frame = f, s->waits = f.number;
        if (f.changed.empty() || other) return damage(s->at, s->display);
        for (auto r : rects_of(f.changed)) {
            r.x += s->at.x, r.y += s->at.y;
            damage(meet(r, s->at), s->display);
        }
    }

    void take(const Set& set, Handles) {
        auto* const s = at(set.display);
        if (!s) return;
        s->flags = (s->flags & ~(dis::whole_screen | dis::put_away)) | (set.flags & (dis::whole_screen | dis::put_away));
        if (set.width && set.height && s->as != As::window) {
            damage(s->around());
            s->logical_width = set.width * 120 / screen_.density, s->logical_height = set.height * 120 / screen_.density;
            lay(*s, at(s->of), {});
            says(*s);
            damage(s->around());
        }
        if (set.flags & dis::before_others) raise(set.display);
        if (set.flags & dis::put_away) {
            damage(whole());
            if (typed_to_ == set.display) typed_to_ = 0, type_to(front());
        }
        refresh_flags();
        moves(x_, y_, now());
    }
    // One comes before the others, with what is of it.
    void raise(std::uint32_t display) {
        const auto root = [&](std::uint32_t d) {
            for (auto* s = at(d); s && s->of; s = at(d)) d = s->of;
            return d;
        };
        const auto family = root(display);
        std::ranges::stable_partition(shapes_, [&](const Shape& s) { return root(s.display) != family; });
        for (auto& s : shapes_)
            if (root(s.display) == family) s.flags &= ~dis::put_away;
        damage(whole());
        type_to(top_of(family));
    }
    // Who is typed to of a window and its dialogs: the last of these.
    std::uint32_t top_of(std::uint32_t display) {
        for (const auto& s : shapes_ | std::views::reverse)
            if (s.of == display && !beside(s.as)) return top_of(s.display);
        return display;
    }

    void take(const Pointer& p, Handles) {
        if (auto* const s = at(p.display)) s->cursor = p, shows_pointer();
    }
    void take(const Hold& h, Handles) {
        if (auto* const s = at(h.display)) s->holds = h.pointer, shows_pointer();
    }
    void take(const Typing& t, Handles) {
        if (auto* const s = at(t.display)) s->wants_text = t.wanted;
    }

    // ── what is heard below ─────────────────────────────────────────

    void listen() {
        std::vector<link::Held> handles;
        while (auto m = below_->hear(handles))
            std::visit([&]<class M>(const M& each) {
                if constexpr (requires { on(each); }) on(each);
            }, *m);
    }
    void on(const Display& d) {
        const auto mode = Mode::of(d.mode);
        if (screen_.display != 0 && d.display != screen_.display) return;    // the first one is the screen
        const bool first = screen_.display == 0;
        const bool same = !first && mode == Mode::of(screen_.mode) && d.density == screen_.density;
        screen_ = d;
        if (same) return;
        width_ = static_cast<std::int32_t>(mode.width), height_ = static_cast<std::int32_t>(mode.height);
        if (first) below_->say(Take{d.display, 0}), x_ = width_ / 2, y_ = height_ / 2;
        for (auto& s : shapes_) lay(s, at(s.of), {}), says(s);
        damage(whole());
        shows_pointer();
    }
    void on(const Gone& g) {
        devices_.erase(g.number);
        if (g.number != screen_.display) return;
        screen_ = {};
        in_flight_.reset();
    }
    void on(const Shown& s) {
        if (!in_flight_ || in_flight_->number != s.number) return;
        for (const auto& [display, number] : std::exchange(in_flight_, std::nullopt)->of) tell(Shown{display, number, s.when});
    }
    void on(const input::Layout& layout) { keyboard_.hear(layout), tell(layout); }
    void on(const input::Capabilities& c) {
        devices_[c.device] = c;
        if (c.kinds & input::kind::keyboard) tell(input::Capabilities{.device = c.device, .kinds = input::kind::keyboard});
    }
    void on(const input::Report& r) {
        const auto device = devices_.find(r.device);
        if (device == devices_.end()) return;
        std::vector<Event> events;
        for (const auto p : r.events) events.push_back(Event::of(p));
        const auto kinds = device->second.kinds;
        if (kinds & input::kind::keyboard) typed(r.device, events, r.when);
        if (kinds & (input::kind::pointer | input::kind::pen)) pointed(events, r.when);
        if (kinds & input::kind::touch) touched(device->second, events, r.when);
    }

    // ── keys ────────────────────────────────────────────────────────

    void typed(std::uint32_t device, std::span<const Event> events, std::uint64_t when) {
        for (const auto& e : events) {
            if (e.type != ev::key || (e.code >= 0x100 && e.code < 0x160)) continue;
            const auto [symbol, held] = keyboard_.strikes(e.code, e.value);
            e.value ? void(keys_.insert({device, e.code})) : void(keys_.erase({device, e.code}));
            // From one window to the next, where there are several: the way a person knows.
            if (symbol == keys::sym::tab && (held & opensal::mod::alt) && std::ranges::count(shapes_, As::window, &Shape::as) > 1) {
                if (e.value == 1) raise(std::ranges::find(shapes_, As::window, &Shape::as)->display), refresh_flags();
                continue;
            }
            if (typed_to_ == 0) continue;
            tell(input::Report{device, when, {e.packed()}});
            const auto* const s = at(typed_to_);
            if (const auto c = keys::written(symbol, held); s && s->wants_text && e.value && c >= U' ' && c != 0x7f) tell(Text{s->display, true, keys::utf8(c), 0, 0});
        }
    }
    void type_to(std::uint32_t display) {
        if (display == typed_to_) return;
        // What a person holds is let go for who was typed to.
        for (const auto& [device, code] : keys_) tell(input::Report{device, now(), {Event{ev::key, code, 0}.packed()}});
        typed_to_ = display;
        refresh_flags();
    }

    // ── the pointer ─────────────────────────────────────────────────

    // The topmost that takes a pointer there. One that a modal dialog keeps a person from takes none.
    std::uint32_t beneath(std::int32_t x, std::int32_t y) const {
        for (const auto& s : shapes_ | std::views::reverse) {
            if (s.as == As::tip || (s.flags & dis::put_away) || !s.has(x, y)) continue;
            const bool kept = std::ranges::any_of(shapes_, [&](const Shape& other) { return other.as == As::modal && other.of == s.display; });
            return kept ? 0 : s.display;
        }
        return 0;
    }
    void report(std::vector<Event> events, std::uint64_t when) {
        input::Report r{.device = kPointer, .when = when};
        for (const auto& e : events) r.events.push_back(e.packed());
        tell(r);
    }
    void leave(std::uint64_t when) {
        if (over_ == 0) return;
        report({{ev::key, ev::here, 0}}, when);
        over_ = 0;
        tell(input::Capabilities{.device = kPointer, .kinds = input::kind::pointer});
    }
    std::vector<Event> place_upon(const Shape& s) const {
        const auto axis = [](std::int32_t at, std::int32_t from, std::int32_t size) {
            return static_cast<std::int32_t>(std::clamp<std::int64_t>((std::int64_t{at} - from) * input::kAxisMost / std::max(size - 1, 1), 0, input::kAxisMost));
        };
        return {{ev::abs, ev::abs_x, axis(x_, s.at.x, s.at.width)}, {ev::abs, ev::abs_y, axis(y_, s.at.y, s.at.height)}};
    }
    void moves(std::int32_t x, std::int32_t y, std::uint64_t when) {
        x_ = std::clamp(x, 0, std::max(width_ - 1, 0)), y_ = std::clamp(y, 0, std::max(height_ - 1, 0));
        const auto to = pressed_on_ ? pressed_on_ : beneath(x_, y_);
        if (to != over_) {
            leave(when);
            if (to) {
                over_ = to;
                tell(input::Capabilities{.device = kPointer, .kinds = input::kind::pointer, .display = to, .axes = {ev::abs_x, 0, input::kAxisMost, ev::abs_y, 0, input::kAxisMost}});
                report({{ev::key, ev::here, 1}}, when);
            }
            shows_pointer();
        }
        if (const auto* const s = at(over_)) report(place_upon(*s), when);
        if (screen_.display) below_->say(Point{screen_.display, static_cast<std::uint32_t>(x_), static_cast<std::uint32_t>(y_)});
    }
    void pointed(std::span<const Event> events, std::uint64_t when) {
        std::int32_t right = 0, down = 0;
        std::optional<std::int32_t> x, y;
        std::vector<Event> turns;
        for (const auto& e : events) {
            if (e.type == ev::rel && e.code == ev::rel_x) right += e.value;
            else if (e.type == ev::rel && e.code == ev::rel_y) down += e.value;
            else if (e.type == ev::rel) turns.push_back(e);
            else if (e.type == ev::abs && e.code == ev::abs_x) x = static_cast<std::int32_t>(std::int64_t{e.value} * (width_ - 1) / input::kAxisMost);
            else if (e.type == ev::abs && e.code == ev::abs_y) y = static_cast<std::int32_t>(std::int64_t{e.value} * (height_ - 1) / input::kAxisMost);
        }
        const auto* const holder = at(typed_to_);
        if (holder && holder->holds) {    // it stays where it is, and its motion is told alone
            if (x) right += *x - std::exchange(held_x_, *x);
            if (y) down += *y - std::exchange(held_y_, *y);
            if (right || down) report({{ev::rel, ev::rel_x, right}, {ev::rel, ev::rel_y, down}}, when);
        } else if (x || y || right || down) {
            held_x_ = x.value_or(x_), held_y_ = y.value_or(y_);
            moves(x.value_or(x_) + right, y.value_or(y_) + down, when);
        }
        for (const auto& e : events)
            if (e.type == ev::key && ((e.code >= ev::left && e.code <= ev::extra) || e.code == ev::touch)) presses(e.code == ev::touch ? ev::left : e.code, e.value != 0, when);
        if (!turns.empty() && over_) report(std::move(turns), when);
    }
    void presses(std::uint16_t button, bool down, std::uint64_t when) {
        if (down) {
            if (buttons_.empty()) {
                pressed_on_ = over_;
                dismiss(over_);
                if (const auto* s = at(over_); s && s->as != As::list && s->as != As::tip) {
                    if (!beside(s->as) && s->display != typed_to_) raise(s->display), refresh_flags();
                    type_to(over_);
                }
            }
            buttons_.insert(button);
        } else buttons_.erase(button);
        if (over_) report({{ev::key, button, down}}, when);
        if (buttons_.empty() && std::exchange(pressed_on_, 0)) moves(x_, y_, when);
    }
    // What popped up goes when a person presses elsewhere, but for what they press upon and that is of.
    void dismiss(std::uint32_t pressed) {
        std::set<std::uint32_t> stays;
        for (const auto* s = at(pressed); s; s = at(s->of)) stays.insert(s->display);
        std::vector<std::uint32_t> go;
        for (const auto& s : shapes_)
            if (beside(s.as) && !stays.contains(s.display)) go.push_back(s.display);
        for (const auto d : go) goes(d, "a person pressed elsewhere");
    }

    // A finger is told of upon the surface it came down on.
    void touched(const input::Capabilities& device, std::span<const Event> events, std::uint64_t when) {
        const auto value = [&](std::uint16_t code) -> std::optional<std::int32_t> {
            for (const auto& e : events)
                if (e.type == ev::abs && e.code == code) return e.value;
            return std::nullopt;
        };
        if (!fingers_on_) {
            const auto x = value(ev::abs_touch_x), y = value(ev::abs_touch_y);
            if (!x || !y) return;
            fingers_on_ = beneath(static_cast<std::int32_t>(std::int64_t{*x} * (width_ - 1) / input::kAxisMost), static_cast<std::int32_t>(std::int64_t{*y} * (height_ - 1) / input::kAxisMost));
            dismiss(fingers_on_);
            if (const auto* s = at(fingers_on_); s && s->as != As::list) type_to(fingers_on_);
            tell(input::Capabilities{.device = kFingers, .kinds = input::kind::touch, .display = fingers_on_, .axes = device.axes});
        }
        const auto* const s = at(fingers_on_);
        input::Report r{.device = kFingers, .when = when};
        for (auto e : events) {
            const auto upon = [&](std::int32_t v, std::int32_t all, std::int32_t from, std::int32_t size) {
                const auto pixel = std::int64_t{v} * (all - 1) / input::kAxisMost - from;
                return static_cast<std::int32_t>(std::clamp<std::int64_t>(pixel * input::kAxisMost / std::max(size - 1, 1), 0, input::kAxisMost));
            };
            if (e.type == ev::abs && e.code == ev::abs_slot) slot_ = e.value;
            else if (e.type == ev::abs && e.code == ev::abs_tracking) e.value >= 0 ? void(down_.insert(slot_)) : void(down_.erase(slot_));
            else if (s && e.type == ev::abs && e.code == ev::abs_touch_x) e.value = upon(e.value, width_, s->at.x, s->at.width);
            else if (s && e.type == ev::abs && e.code == ev::abs_touch_y) e.value = upon(e.value, height_, s->at.y, s->at.height);
            r.events.push_back(e.packed());
        }
        if (s) tell(r);
        if (down_.empty()) fingers_on_ = 0;
    }

    void shows_pointer() {
        if (!screen_.display) return;
        const auto* const s = at(over_);
        const auto* const holder = at(typed_to_);
        Pointer p{.display = screen_.display};
        if (holder && holder->holds) {}    // none
        else if (s && s->cursor.memory) p = s->cursor, p.display = screen_.display;
        else {
            const auto name = s ? s->cursor.name : std::string{"default"};
            if (names_ || name.empty()) p.name = name;
            else p = picture(name), p.display = screen_.display;
        }
        below_->say(p);
    }
    Pointer picture(const std::string& name) {
        const auto scale = std::max(1u, (screen_.density + 60) / 120);
        auto& known = pictures_[{name, scale}];
        if (!known.second) {
            const auto drawn = pointer_picture(name, scale);
            auto memory = own(drawn.pixels.size() * 4);
            if (!memory) return {};
            std::ranges::copy(std::as_bytes(std::span(drawn.pixels)), memory->second->bytes().begin());
            known = {Pointer{.memory = memory->first, .width = drawn.side, .height = drawn.side, .hot_x = drawn.hot_x, .hot_y = drawn.hot_y}, memory->second};
        }
        return known.first;
    }

    // ── what is seen ────────────────────────────────────────────────

    std::optional<std::pair<std::uint32_t, std::shared_ptr<link::Shared>>> own(std::uint64_t bytes) {
        const auto unit = std::max(below_->memory_unit(), link::Shared::unit());
        auto memory = link::Shared::make((bytes + unit - 1) / unit * unit);
        if (!memory) return std::nullopt;
        const auto number = kOwn + ++owned_;
        below_->say(provider::Memory{number, (*memory)->bytes().size()}, std::span(&(*memory)->file(), 1));
        return std::pair{number, *std::move(memory)};
    }

    // `by`: it is what one window drew, for when that window is all there is to be seen.
    void damage(Rect r, std::uint32_t by = 0) {
        r = meet(r, whole());
        if (none(r)) return;
        for (auto* list : {&two_[0].stale, &two_[1].stale}) {
            list->push_back(r);
            if (list->size() > 64) *list = {whole()};
        }
        if (by && by == direct_) direct_changed_.push_back(r);
        else direct_ = 0;
        dirty_ = true;
    }

    void compose() {
        if (!dirty_ || in_flight_ || !screen_.display) return;
        dirty_ = false;
        In next{.number = ++frames_};
        for (auto& s : shapes_)
            if (s.waits && (s.flags & dis::seen)) next.of.emplace_back(s.display, *std::exchange(s.waits, std::nullopt));
        // A window that has the screen to itself is not copied: its own memory is shown.
        std::vector<const Shape*> seen;
        for (const auto& s : shapes_)
            if (!(s.flags & dis::put_away)) seen.push_back(&s);
        const auto* const last = seen.empty() ? nullptr : seen.back();
        if (last && last->as == As::window && last->frame && last->frame->width == static_cast<std::uint32_t>(width_) && last->frame->height == static_cast<std::uint32_t>(height_)) {
            auto f = *last->frame;
            f.display = screen_.display, f.number = next.number;
            f.changed = direct_ == last->display ? packed(direct_changed_) : std::vector<std::uint32_t>{};
            direct_ = last->display;
            direct_changed_.clear();
            in_flight_ = std::move(next);
            return void(below_->say(f));
        }
        direct_ = 0, direct_changed_.clear();
        auto& into = two_[draws_];
        const auto stride = static_cast<std::uint32_t>(width_) * 4;
        const auto bytes = std::uint64_t{stride} * static_cast<std::uint32_t>(height_);
        if (!into.memory || into.memory->bytes().size() < bytes || into.width != width_) {
            if (into.memory) below_->say(provider::Forget{into.number});
            auto memory = own(bytes);
            if (!memory) return;
            into.number = memory->first, into.memory = memory->second, into.width = width_;
            into.stale = {whole()};
        }
        const auto row = [&](std::int32_t y) { return reinterpret_cast<std::uint32_t*>(into.memory->bytes().data()) + std::ptrdiff_t{width_} * y; };
        for (const auto& r : into.stale) {
            for (auto y = r.y; y < r.y + r.height; ++y) std::fill_n(row(y) + r.x, r.width, kNothing);
            for (const auto* s : seen) draw(*s, r, row);
        }
        Frame f{.display = screen_.display, .number = next.number, .memory = into.number, .stride = stride, .width = static_cast<std::uint32_t>(width_), .height = static_cast<std::uint32_t>(height_)};
        // What the one before did not have, which is seen now.
        f.changed = packed(into.stale);
        into.stale.clear();
        draws_ = 1 - draws_;
        in_flight_ = std::move(next);
        below_->say(f);
    }
    void draw(const Shape& s, const Rect& in, const auto& row) const {
        const auto edge = meet(s.around(), in);
        if (none(edge)) return;
        const bool edged = s.framed && s.as != As::window;
        for (auto y = edge.y; y < edge.y + edge.height; ++y) {
            auto* const to = row(y);
            const auto inner = meet({edge.x, y, edge.width, 1}, s.at);
            if (edged && none(inner)) std::fill_n(to + edge.x, edge.width, kEdge);
            else if (edged) {
                if (edge.x < s.at.x) to[edge.x] = kEdge;
                if (edge.x + edge.width > s.at.x + s.at.width) to[edge.x + edge.width - 1] = kEdge;
            }
            if (none(inner)) continue;
            const auto n = y - s.at.y;
            const auto there = s.frame && n < static_cast<std::int32_t>(s.frame->height) ? std::clamp(static_cast<std::int32_t>(s.frame->width) - (inner.x - s.at.x), 0, inner.width) : 0;
            if (there > 0) {
                const auto* from = reinterpret_cast<const std::uint32_t*>(s.memory->bytes().data() + s.frame->offset + std::uint64_t{s.frame->stride} * static_cast<std::uint32_t>(n)) + (inner.x - s.at.x);
                if (s.framed) std::transform(from, from + there, to + inner.x, [](std::uint32_t p) { return p | 0xff000000; });    // opaque, whatever it says
                else over(to + inner.x, from, there);
            }
            if (edged || s.as == As::window) std::fill_n(to + inner.x + there, inner.width - there, kNothing);
        }
    }
    // One picture's pixels over another's, colours multiplied by the opacity.
    static void over(std::uint32_t* to, const std::uint32_t* from, std::int32_t count) {
        for (std::int32_t i = 0; i < count; ++i) {
            const auto p = from[i];    // once: whoever it belongs to may write it at any time
            const auto opaque = p >> 24;
            if (opaque == 255) { to[i] = p; continue; }
            if (p == 0) continue;
            const auto under = to[i], left = 255 - opaque;
            const auto part = [&](int shift) { return std::min(255u, (p >> shift & 255) + ((under >> shift & 255) * left + 127) / 255) << shift; };
            to[i] = part(24) | part(16) | part(8) | part(0);
        }
    }

    struct In { std::uint64_t number { 0 }; std::vector<std::pair<std::uint32_t, std::uint64_t>> of; };    // a frame that is not shown yet, and whose frames it has
    struct Two { std::uint32_t number { 0 }; std::shared_ptr<link::Shared> memory; std::int32_t width { 0 }; std::vector<Rect> stale; };

    std::unique_ptr<Stage>                       below_;
    bool                                         names_;            // it has pointers by name
    std::deque<display::Message>                 out_;
    Display                                      screen_;
    std::int32_t                                 width_ { 0 }, height_ { 0 };
    std::vector<Shape>                           shapes_;           // the last is before the others
    link::Memories                               memories_;
    std::map<std::uint32_t, input::Capabilities> devices_;
    keys::Keyboard                               keyboard_;
    std::set<std::pair<std::uint32_t, std::uint16_t>> keys_;        // that are held
    std::set<std::uint16_t>                      buttons_;
    std::uint32_t                                typed_to_ { 0 }, over_ { 0 }, pressed_on_ { 0 }, fingers_on_ { 0 };
    std::int32_t                                 x_ { 0 }, y_ { 0 }, held_x_ { 0 }, held_y_ { 0 }, slot_ { 0 };
    std::set<std::int32_t>                       down_;             // fingers
    std::map<std::pair<std::string, std::uint32_t>, std::pair<Pointer, std::shared_ptr<link::Shared>>> pictures_;
    std::array<Two, 2>                           two_;
    std::size_t                                  draws_ { 0 };
    std::optional<In>                            in_flight_;
    std::uint64_t                                frames_ { 0 };
    std::uint32_t                                owned_ { 0 }, direct_ { 0 };
    std::vector<Rect>                            direct_changed_;
    bool                                         dirty_ { false };
};

}  // namespace

namespace {

Raise put_together(Raise monitors, bool always) {
    return [monitors = std::move(monitors), always](std::function<void()> woken) -> std::expected<std::unique_ptr<Stage>, std::string> {
        struct Bell { std::mutex mutex; std::condition_variable rung; bool is { false }; };
        const auto bell = std::make_shared<Bell>();
        auto below = monitors([bell, woken = std::move(woken)] {
            {
                const std::lock_guard held{bell->mutex};
                bell->is = true;
            }
            bell->rung.notify_all();
            woken();
        });
        if (!below) return std::unexpected(below.error());
        if (!always && std::ranges::contains((*below)->parts(), part::hosted)) return below;
        auto made = std::make_unique<Screen>(*std::move(below));
        const auto met = made->meet_screen([&] {
            std::unique_lock held{bell->mutex};
            bell->rung.wait_for(held, std::chrono::milliseconds{200}, [&] { return bell->is; });
            bell->is = false;
        }, now() + 10'000'000'000);
        if (!met) return std::unexpected(met.error());
        return made;
    };
}

}  // namespace

Raise upon_one(Raise monitors) { return put_together(std::move(monitors), true); }
Raise as_it_can(Raise displays) { return put_together(std::move(displays), false); }

}  // namespace osal
