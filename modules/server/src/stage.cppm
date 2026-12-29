// osal.stage: where the displays come from that a program's surfaces lie on. It is openhal's conversation (§6), from the side of
// who asks for displays: the provider of another system's windows holds it, and so does what puts them all upon one screen.
export module osal.stage;

import std;
export import openhal.client.displays;

export namespace osal {

namespace display = openhal::display;
namespace input = openhal::input;
namespace link = openhal::link;
namespace provider = openhal::provider;

class Stage {
public:
    virtual ~Stage() = default;
    // The parts, by openhal's names (§6.3, §6.10): `hosted` and `input` at least, or no surface can be shown.
    virtual std::vector<std::string> parts() const = 0;
    virtual std::uint64_t memory_unit() const = 0;
    // False when it is gone. The handles stay the caller's.
    virtual bool say(const display::Message& message, std::span<const link::Held> handles = {}) = 0;
    // What has come, one by one, and the handles beside it; nothing when there is no more now.
    virtual std::optional<display::Message> hear(std::vector<link::Held>& handles) = 0;
    virtual bool over() const = 0;
};

// Makes one. `woken` is called, from any thread, when there is something to hear. It may be called for as long as somebody has
// it: after the end it wakes nobody.
using Raise = std::function<std::expected<std::unique_ptr<Stage>, std::string>(std::function<void()> woken)>;

// The displays of a provider: `named`, or the one OPENHAL_DISPLAY names, or `openhal-display`; one that is started has these words.
Raise provided(std::vector<std::string> words = {}, std::string named = {});
// Or the one at the other end.
Raise provided_by(link::Provider provider);

}  // namespace osal

module :private;

namespace osal {
namespace {

class Provided final : public Stage {
public:
    explicit Provided(std::shared_ptr<openhal::client::Displays> displays) : displays_{std::move(displays)} {}
    std::vector<std::string> parts() const override { return displays_->parts(); }
    std::uint64_t memory_unit() const override { return displays_->hello().memory_unit; }
    bool say(const display::Message& message, std::span<const link::Held> handles) override { return displays_->say(message, handles); }
    std::optional<display::Message> hear(std::vector<link::Held>& handles) override { return displays_->next(&handles); }
    bool over() const override { return displays_->over(); }

private:
    std::shared_ptr<openhal::client::Displays> displays_;
};

std::expected<std::unique_ptr<Stage>, std::string> of(std::expected<std::shared_ptr<openhal::client::Displays>, std::string> met) {
    if (!met) return std::unexpected(met.error());
    return std::make_unique<Provided>(*std::move(met));
}

}  // namespace

Raise provided(std::vector<std::string> words, std::string named) {
    return [words = std::move(words), named = std::move(named)](std::function<void()> woken) {
        return of(link::reach("OPENHAL_DISPLAY", "openhal-display", words, named).and_then([&](link::Provider p) { return openhal::client::Displays::at(std::move(p), std::move(woken)); }));
    };
}

Raise provided_by(link::Provider provider) {
    return [provider = std::move(provider)](std::function<void()> woken) { return of(openhal::client::Displays::at(provider, std::move(woken))); };
}

}  // namespace osal
