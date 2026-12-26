// The rules of windows before a system's own, by the program that has them: OSAL_TEST_DISPLAYS names ohal's `openhal-display`. No
// person is there, so nothing is asked that a person has to do. (CI: a virtual X server, and the desktops of macOS and Windows.)
import std;
import mcpplibs.mtest;
import opensal.conformance.surface;
import osal.server;

using namespace mcpplibs::mtest;
using namespace osal;

namespace {

struct Alone {
    std::shared_ptr<link::End>                 program;
    std::unique_ptr<link::Inbox>               inbox;
    std::vector<std::shared_ptr<link::Shared>> made;
    std::jthread                               serves;

    Alone() {
        const auto* displays = std::getenv("OSAL_TEST_DISPLAYS");
        if (!displays) skip("OSAL_TEST_DISPLAYS names no program that has a system's windows");
        auto ends = link::End::pair();
        expect(fatal(ends.has_value()));
        serves = std::jthread{[end = std::move(ends->second), displays]() mutable { serve(std::move(end), provided({}, displays)); }};
        program = std::move(ends->first);
        inbox = std::make_unique<link::Inbox>(program);
    }
    ~Alone() { inbox.reset(), program.reset(); }

    std::span<std::byte> memory(std::uint64_t bytes) {
        auto shared = link::Shared::make(bytes);
        return shared ? made.emplace_back(*std::move(shared))->bytes() : std::span<std::byte>{};
    }
    void send(const surface::Message& m) {
        const bool file = provider::handles_of(m) == 1 && !made.empty();
        program->send(surface::encode(m), file ? std::span(&made.back()->file(), 1) : std::span<const link::Held>{});
    }
    std::optional<surface::Message> receive() {
        const auto received = inbox->wait(std::chrono::seconds{20});
        if (!received) return std::nullopt;
        auto m = surface::decode(received->bytes);
        return m ? std::optional(*std::move(m)) : std::nullopt;
    }
    std::vector<std::string> contents() const { return {}; }
    void gives(std::uint64_t, const std::string&, const std::string&) {}
    bool types(std::uint32_t, std::uint32_t, bool) { return false; }
    bool points(std::uint32_t, double, double) { return false; }
    bool presses(std::uint32_t, std::uint32_t, bool) { return false; }
    bool turns(std::uint32_t, std::int32_t) { return false; }
    bool writes(std::uint32_t, const std::string&, bool) { return false; }
    bool resizes(std::uint32_t, std::uint32_t, std::uint32_t) { return false; }
    bool closes(std::uint32_t) { return false; }
    bool looks_at(std::uint32_t) { return false; }
    bool copies(const std::string&, const std::string&) { return false; }
    std::optional<std::string> pastes(const std::string&) { return std::nullopt; }
    bool drops(std::uint32_t, double, double, const std::string&, const std::string&) { return false; }
    std::optional<opensal::conformance::Sight> sees(std::uint32_t) { return std::nullopt; }
};
static_assert(opensal::conformance::Harness<Alone>);

}  // namespace

UTest System__WindowsHoldBeforeASystemsOwn{"System.WindowsHoldBeforeASystemsOwn", tag{"system"}, clause{"SAL-SYSTEM"}, timeout{std::chrono::minutes{3}}, [] {
    Alone alone;
    const auto report = opensal::conformance::check_windows(alone);
    for (const auto& line : report.failed) expect(false) << line;
    std::println("      {} held", report.held);
}};
