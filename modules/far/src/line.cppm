// osal.far.line: a stream between two devices, and the messages upon it (opensal §10): openhal's (`openhal.far.line`), whose messages are a
// program's surfaces here.
export module osal.far.line;

import std;
export import openhal.far.line;
export import opensal.surface;

export namespace osal::far {

using openhal::far::Way;

// A message, and what belongs to it (opensal §10.2).
struct Carried {
    opensal::surface::Message message;
    std::vector<std::byte>    content;
};
inline constexpr std::uint64_t kMostContent = openhal::stream::kMostContent;    // of one message

class Line {
public:
    // `woken` is called, from any thread, when something has come, was taken, or the stream has ended.
    Line(std::shared_ptr<Way> way, std::function<void()> woken);

    // It goes after what was said before. `counted`: `taken` tells of it.
    void say(Carried carried, std::uint64_t counted = 0) { line_.say({opensal::surface::encode(carried.message), std::move(carried.content)}, counted); }
    void say(opensal::surface::Message message) { say(Carried{std::move(message), {}}); }
    // The next that has come; none when there is none now.
    std::optional<Carried> next();
    using Taken = openhal::far::Line::Taken;
    std::optional<Taken> taken() { return line_.taken(); }
    // Nothing is left of what came, and nothing more comes.
    bool over() const { return line_.over(); }
    // Why, where the other side said what is no message; empty where the stream has ended by itself.
    std::string why() const { return line_.why(); }
    // What was said is let go, at most so long from now.
    void finish(std::chrono::nanoseconds most) { line_.finish(most); }

private:
    openhal::far::Line line_;
};

}  // namespace osal::far

module :private;

import opensal.stream;

namespace osal::far {

Line::Line(std::shared_ptr<Way> way, std::function<void()> woken) : line_{std::move(way), std::move(woken), opensal::stream::measure} {}

std::optional<Carried> Line::next() {
    auto one = line_.next();
    if (!one) return std::nullopt;
    // That it is a message is known: it was measured.
    return Carried{*opensal::surface::decode(one->message), std::move(one->content)};
}

}  // namespace osal::far
