// letter: a small program with windows, for a person who tries them and for the checks: what is typed stands in it, what is copied
// or dropped is taken, and the other button opens a menu. It says what happens to it, a line each, on its output.
//
//   letter            until its windows are closed
//   letter --check    opens what it has, draws it, and ends: 0 when all of it was seen
import std;
import opensal.keys;
import osal.client;
import osal.letters;

using namespace opensal::surface;
using osal::client::Window;
namespace is = opensal::is;
namespace button = opensal::button;

namespace {

constexpr std::string_view kText = "text/plain;charset=utf-8";
constexpr std::uint32_t    kPaper = 0xfffdf6e3, kDark = 0xff002b36, kInk = 0xff073642, kLight = 0xffeee8d5, kMark = 0xffb58900;

class Letter {
public:
    explicit Letter(std::shared_ptr<osal::client::Surfaces> to) : to_{std::move(to)} { opens(); }

    int run(bool check) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds{30};
        if (check) opens();
        while (!windows_.empty()) {
            std::vector<openhal::link::Held> handles;
            const auto m = to_->wait(std::chrono::milliseconds{500}, &handles);
            if (!m && to_->over()) return said("the provider is gone"), 1;
            if (m) hear(*m, handles);
            draws();
            if (check && std::ranges::all_of(windows_, [](const auto& w) { return w->state().size != 0 && w->drawn; })) return said("all was seen"), 0;
            if (check && std::chrono::steady_clock::now() > end) return said("not all was seen"), 1;
        }
        return said("closed"), 0;
    }

private:
    struct Page : Window {
        using Window::Window;
        bool menu { false }, dirty { true }, drawn { false };
        bool hear(const Message& m) {
            const auto size = state().size;
            const bool mine = Window::hear(m);
            if (state().size != size) dirty = true;
            if (const auto* s = std::get_if<Shown>(&m); s && mine && s->when) drawn = true;
            return mine;
        }
    };

    static void said(std::string_view what) { std::cout << what << std::endl; }

    void opens() {
        const auto n = windows_.size() + 1;
        windows_.push_back(std::make_unique<Page>(to_, Open{.title = n == 1 ? "A letter" : std::format("A letter, {}", n), .name = "osal-letter", .width = 480, .height = 320}));
    }
    Page* at(std::uint32_t number) {
        const auto w = std::ranges::find(windows_, number, [](const auto& each) { return each->number(); });
        return w == windows_.end() ? nullptr : w->get();
    }
    void changed() {
        for (auto& w : windows_) w->dirty = true;
    }

    void hear(const Message& message, std::span<const openhal::link::Held> handles) {
        for (auto& w : windows_) w->hear(message);
        if (std::erase_if(windows_, [](const auto& w) { return w->gone().has_value(); })) changed();
        if (const auto* s = std::get_if<State>(&message); s && (s->flags & is::typed_to))
            if (const auto* w = at(s->surface); w && !w->menu) to_->say(Typing{.surface = s->surface, .wanted = true, .x = 16, .y = 32, .width = 1, .height = 16, .purpose = Purpose::lines});
        if (const auto* a = std::get_if<Asked>(&message)) std::erase_if(windows_, [&](const auto& w) { return w->number() == a->surface; });
        if (const auto* t = std::get_if<Text>(&message)) writes(*t);
        if (const auto* k = std::get_if<Key>(&message); k && k->press != Press::up) key(*k);
        if (const auto* p = std::get_if<Pointer>(&message)) points(*p);
        if (const auto* o = std::get_if<Offer>(&message)) {
            if (o->place == Place::clipboard) copied_ = *o;
            else if (o->dropped) to_->say(Ask{o->number, std::ranges::contains(o->types, kFiles) ? std::string(kFiles) : o->types.empty() ? "" : o->types.front(), 0});
        }
        if (const auto* g = std::get_if<Give>(&message)) {
            if (const auto what = osal::client::content(*g, handles)) {
                const std::string text{reinterpret_cast<const char*>(what->data()), what->size()};
                if (g->type == kText) text_ += text;
                said(std::format("pasted {} of {} bytes", g->type, what->size())), changed();
            } else said("nothing was pasted");
        }
        if (const auto* f = std::get_if<Files>(&message))
            for (const auto& name : f->names) text_ += "\n" + name, said(std::format("dropped {}", name)), changed();
        if (const auto* a = std::get_if<Ask>(&message)) osal::client::give(*to_, *a, std::as_bytes(std::span(text_)));
        if (const auto* e = std::get_if<openhal::provider::Ended>(&message)) said(std::format("ended: {}", e->reason));
    }

    void writes(const Text& t) {
        composed_ = t.typed ? "" : t.text;
        if (t.typed) text_ += t.text, said(std::format("typed {}", t.text));
        changed();
    }
    void key(const Key& k) {
        using namespace opensal;
        const bool command = k.modifiers & (mod::ctrl | mod::super);
        if (keys::pastes(k.symbol, k.modifiers) && copied_ && std::ranges::contains(copied_->types, kText)) to_->say(Ask{copied_->number, std::string(kText), k.act});
        else if (command && (k.symbol == 'c' || k.symbol == 'C')) to_->say(Offer{.number = ++offers_, .act = k.act, .types = {std::string(kText)}}), said("copied");
        else if (k.symbol == keys::sym::back_space) {
            while (!text_.empty() && (static_cast<unsigned char>(text_.back()) & 0xc0) == 0x80) text_.pop_back();
            if (!text_.empty()) text_.pop_back();
        } else if (k.symbol == keys::sym::enter) text_ += '\n';
        else if (k.symbol == keys::sym::escape) std::erase_if(windows_, [](const auto& w) { return w->menu; });
        changed();
    }
    void points(const Pointer& p) {
        auto* const w = at(p.surface);
        if (!w || p.does != Does::presses) return;
        const auto y = opensal::logical(p.y);
        if (w->menu) {
            std::erase_if(windows_, [](const auto& each) { return each->menu; });
            if (y < 28) opens(), said("another window");
            else to_->say(Offer{.number = ++offers_, .act = p.act, .types = {std::string(kText)}}), said("copied");
        } else if (p.button == button::right) {
            auto menu = std::make_unique<Page>(to_, Pop{.of = p.surface, .x = static_cast<std::uint32_t>(static_cast<std::int32_t>(opensal::logical(p.x))), .y = static_cast<std::uint32_t>(static_cast<std::int32_t>(y)),
                                                        .side = opensal::Side::below, .takes = Takes::keys, .width = 150, .height = 56});
            menu->menu = true;
            windows_.push_back(std::move(menu)), said("a menu");
        }
    }

    void draws() {
        for (auto& w : windows_) {
            if (!w->dirty) continue;
            const auto canvas = w->next();
            if (!canvas) continue;
            const auto scale = std::max(1u, (w->state().density + 60) / 120);
            for (std::uint32_t y = 0; y < canvas->height; ++y) std::ranges::fill(std::span(canvas->row(y), canvas->width), w->menu ? kDark : kPaper);
            const auto write = [&](std::string_view line, std::uint32_t x, std::uint32_t y, std::uint32_t colour) {
                osal::letters(line, scale * 2, [&](std::uint32_t at, std::uint32_t row, std::uint32_t side) {
                    for (auto n = y * scale + row; n < std::min(y * scale + row + side, canvas->height); ++n)
                        if (x * scale + at < canvas->width) std::ranges::fill(std::span(canvas->row(n) + x * scale + at, std::min(side, canvas->width - x * scale - at)), colour);
                });
            };
            if (w->menu) write("another", 10, 8, kLight), write("copy", 10, 34, kLight);
            else {
                std::uint32_t y = 16;
                for (const auto line : text_ + composed_ | std::views::split('\n')) write(std::string_view(line), 16, y, composed_.empty() ? kInk : kMark), y += 20;
            }
            w->show();
            w->dirty = false;
        }
    }

    std::shared_ptr<osal::client::Surfaces> to_;
    std::vector<std::unique_ptr<Page>>      windows_;
    std::string                             text_ { "dear reader,\n" }, composed_;
    std::optional<Offer>                    copied_;
    std::uint64_t                           offers_ { 0 };
};

}  // namespace

int main(int count, char** words) {
    auto to = osal::client::Surfaces::open();
    if (!to) return std::println("letter: {}", to.error()), 1;
    return Letter{*std::move(to)}.run(count > 1 && std::string_view(words[1]) == "--check");
}
