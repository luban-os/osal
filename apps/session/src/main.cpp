// osal-session: what happens to a program's windows is written into a file, or said to it again from one.
//
//   osal-session record <file> -- <program> [words...]
//   osal-session play <file> [--seen <directory>] [--pace <times>] -- <program> [words...]
//
// It starts the program, and is started by it: as the provider of its windows, which the variable OPENSAL names. What the second
// is to do stands in variables of this program's own.
import std;
import mcpplibs.cmdline;
import mcpplibs.os.env;
import mcpplibs.os.process;
import openhal.link;
import osal.headless;
import osal.record;

namespace cl = mcpplibs::cmdline;
namespace os = mcpplibs::os;
namespace link = openhal::link;

namespace {

constexpr const char *kFile = "OSAL_SESSION_FILE", *kPlays = "OSAL_SESSION_PLAYS", *kSeen = "OSAL_SESSION_SEEN", *kPace = "OSAL_SESSION_PACE", *kSays = "OSAL_SESSION_SAYS", *kShows = "OSAL_SESSION_SHOWS";
constexpr int         kUsage = 2, kParted = 4;

std::string said(const char* variable) {
    const char* const is = std::getenv(variable);
    return is ? is : "";
}
int wrong(std::string_view what) { return std::println(std::cerr, "osal-session: {}", what), kUsage; }

// Between the program and who shows its windows, until either is gone.
std::expected<void, std::string> records(std::shared_ptr<link::End> program, std::span<const std::string> words) {
    return link::reach(kShows, "osal", words).and_then([&](link::Provider provider) {
        return osal::Recorder::between(std::move(program), provider.end, said(kFile)).transform([&](auto recorder) { recorder->wait(); });
    });
}
// In the place of who shows its windows.
std::expected<void, std::string> plays(std::shared_ptr<link::End> program) {
    const auto session = osal::Session::read(said(kFile));
    if (!session) return std::unexpected(session.error());
    std::map<std::uint32_t, openhal::display::Seen> last;
    const auto pace = said(kPace);
    double     times = 1;
    std::from_chars(pace.data(), pace.data() + pace.size(), times);
    const auto again = osal::say_again(std::move(program), *session, {.pace = times, .given = [&](const osal::Given& given) {
        auto& seen = last[given.surface];
        seen.width = given.width, seen.height = given.height, seen.pixels.assign(given.pixels.begin(), given.pixels.end());
    }});
    if (const auto directory = said(kSeen); !directory.empty()) {
        std::error_code ignored;
        std::filesystem::create_directories(directory, ignored);
        for (const auto& [surface, seen] : last) {
            const auto    bytes = osal::png(seen);
            std::ofstream file{std::filesystem::path{directory} / std::format("{}.png", surface), std::ios::binary};
            if (!file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) return std::unexpected(std::format("{} cannot be written", directory));
        }
    }
    return again;
}

// The program is started, with this one as the provider of its windows.
int starts(const cl::ParsedArgs& words, bool again) {
    std::error_code                ignored;
    const std::vector<std::string> all{words.positionals.begin(), words.positionals.end()};
    if (all.size() < 2) return wrong("which file, and which program? (--help)");
    const auto itself = os::env::image();
    const auto program = os::env::find_executable(all[1]);
    if (!itself || !program) return wrong(std::format("{} is no program", all[1]));
    // What the other one has to say, where it has.
    const auto says = std::filesystem::temp_directory_path() / std::format("osal-session-{}-{}", os::process::self().transform([](const auto& p) { return p.id; }).value_or(0), std::chrono::steady_clock::now().time_since_epoch().count());
    const auto shows = said("OPENSAL").empty() ? link::program_in(std::array{program->parent_path()}, "osal").string() : said("OPENSAL");

    os::process::spawn_options options{.program = *program, .args = {all.begin() + 2, all.end()}};
    options.out = options.err = os::process::stdio::inherit;
    options.bound_lifetime = true;
    options.env = {{"OPENSAL", itself->string()}, {kFile, std::filesystem::absolute(all[0]).string()}, {kPlays, again ? "1" : ""}, {kShows, shows}, {kSays, says.string()},
                   {kSeen, words.value("seen") ? std::filesystem::absolute(*words.value("seen")).string() : ""}, {kPace, words.value("pace").value_or("1")}};
    auto started = os::process::process::spawn(options);
    if (!started) return wrong(started.error().message());
    std::optional<os::process::exit_status> ended;
    // Where the session is over and the program was asked to close, it has a while for it.
    for (int left = 50; !ended && left > 0;) {
        const auto now = started->wait_for(std::chrono::milliseconds{100});
        if (!now) return wrong(now.error().message());
        ended = *now;
        if (again && !ended && std::filesystem::exists(says, ignored)) --left;
    }
    // It may be writing pictures still.
    for (int left = 30; left > 0 && !std::filesystem::exists(says, ignored); --left) std::this_thread::sleep_for(std::chrono::milliseconds{100});
    std::string why = "it opened no windows";
    if (std::ifstream in{says}) why.assign(std::istreambuf_iterator<char>{in}, {});
    std::filesystem::remove(says, ignored);
    if (!ended) started->kill(), why = why.empty() ? "it did not end when its windows were closed" : why;
    if (!why.empty()) return std::println(std::cerr, "osal-session: {}", why), kParted;
    return ended->shell_code();
}

}  // namespace

int main(int count, char** words) {
    if (!said(kSays).empty()) {
        auto program = link::End::given();
        if (!program) return wrong("the program it was started by gave no connection");
        const auto word = std::vector<std::string>(words + 1, words + count);
        const auto done = said(kPlays).empty() ? records(std::move(program), word) : plays(std::move(program));
        const std::filesystem::path says = said(kSays), part = says.string() + ".part";
        std::ofstream{part} << (done ? "" : done.error());
        std::filesystem::rename(part, says);
        return done ? 0 : 1;
    }
    int  status = 0;
    auto line = cl::App("osal-session")
        .description("What happens to a program's windows, kept in a file and said to it again")
        .subcommand(cl::App("record")
            .description("Start a program; what it is told and says of its windows is written")
            .arg(cl::Arg("file").required().help("the session, without a word of what a person wrote"))
            .arg(cl::Arg("program").required().help("after --, with its words"))
            .action([&](const cl::ParsedArgs& args) { status = starts(args, false); }))
        .subcommand(cl::App("play")
            .description("Start a program, and have the same happen to it, without a display")
            .arg(cl::Arg("file").required().help("a session"))
            .arg(cl::Arg("program").required().help("after --, with its words"))
            .option(cl::Option("seen").takes_value().value_name("DIRECTORY").help("the last picture of each window, <surface>.png"))
            .option(cl::Option("pace").takes_value().value_name("TIMES").help("how fast: 2 is twice as fast as it was"))
            .action([&](const cl::ParsedArgs& args) { status = starts(args, true); }));
    const auto parsed = line.run(count, words);
    return parsed != 0 ? parsed : status;
}
