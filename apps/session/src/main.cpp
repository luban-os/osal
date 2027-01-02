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

std::optional<double> number(std::string_view text) {
    double     is = 0;
    const auto [end, why] = std::from_chars(text.data(), text.data() + text.size(), is);
    if (why != std::errc{} || end != text.data() + text.size() || !std::isfinite(is) || is <= 0) return std::nullopt;
    return is;
}
std::string said(const char* variable) {
    const char* const is = std::getenv(variable);
    return is ? is : "";
}
int wrong(std::string_view what) { return std::println(std::cerr, "osal-session: {}", what), kUsage; }

// What one end says of itself to the program that is waited for by the other: its status, and why where it is not 0.
struct Done { int status { 0 }; std::string why; };

// The file of the program's first windows is the one that was named. Another program it starts has windows of its own, and the same
// variables: what happens to those is in <file>.2, and so on.
std::string file_of(int nth) { return nth == 1 ? said(kFile) : std::format("{}.{}", said(kFile), nth); }

// Between the program and who shows its windows, until either is gone.
Done records(std::shared_ptr<link::End> program, const std::string& file, std::span<const std::string> words) {
    auto provider = link::reach(kShows, "osal", words);
    if (!provider) return {kUsage, provider.error()};
    auto recorder = osal::Recorder::between(std::move(program), provider->end, file);
    if (!recorder) return {kUsage, recorder.error()};
    (*recorder)->wait();
    return {};
}
// In the place of who shows its windows.
Done plays(std::shared_ptr<link::End> program, const std::string& file, const std::filesystem::path& directory) {
    const auto session = osal::Session::read(file);
    if (!session) return {kUsage, session.error()};
    std::map<std::uint32_t, openhal::display::Seen> last;
    const auto again = osal::say_again(std::move(program), *session, {.pace = number(said(kPace)).value_or(1), .given = [&](const osal::Given& given) {
        auto& seen = last[given.surface];
        seen.width = given.width, seen.height = given.height, seen.pixels.assign(given.pixels.begin(), given.pixels.end());
    }});
    if (!directory.empty()) {
        std::error_code ignored;
        std::filesystem::create_directories(directory, ignored);
        for (const auto& [surface, seen] : last) {
            const auto    bytes = osal::png(seen);
            std::ofstream out{directory / std::format("{}.png", surface), std::ios::binary};
            if (!out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) return {kUsage, std::format("{} cannot be written", directory.string())};
        }
    }
    return again ? Done{} : Done{kParted, again.error()};
}

// As the provider of a program's windows. That it is there, and how it ended, is a file each in the directory of who started the program.
int provides(std::span<const std::string> words) {
    auto program = link::End::given();
    if (!program) return wrong("the program it was started by gave no connection");
    const std::filesystem::path says = said(kSays);
    int nth = 1;
    while (nth < 100 && !std::ofstream{says / std::to_string(nth), std::ios::noreplace}) ++nth;
    if (nth == 100) return wrong("too many programs with windows, or nobody waits for it");
    const auto seen = said(kSeen);
    const auto done = said(kPlays).empty() ? records(std::move(program), file_of(nth), words) : plays(std::move(program), file_of(nth), seen.empty() || nth == 1 ? seen : std::format("{}.{}", seen, nth));
    const auto part = says / std::format("{}.part", nth);
    std::ofstream{part} << done.status << ' ' << done.why;
    std::filesystem::rename(part, says / std::format("{}.done", nth));
    return done.status;
}
// All of them: nothing as long as one is there still; the first that is wrong.
std::optional<Done> all_done(const std::filesystem::path& says) {
    std::error_code ignored;
    Done            first;
    for (int nth = 1; std::filesystem::exists(says / std::to_string(nth), ignored); ++nth) {
        std::ifstream in{says / std::format("{}.done", nth)};
        Done          done;
        if (!(in >> done.status)) return std::nullopt;
        std::getline(in >> std::ws, done.why);
        if (done.status != 0 && first.status == 0) first = nth == 1 ? done : Done{done.status, std::format("its program {} with windows: {}", nth, done.why)};
    }
    if (!std::filesystem::exists(says / "1", ignored)) return std::nullopt;
    return first;
}

// The program is started, with this one as the provider of its windows.
int starts(const cl::ParsedArgs& words, bool again) {
    std::error_code                ignored;
    const std::vector<std::string> all{words.positionals.begin(), words.positionals.end()};
    if (all.size() < 2) return wrong("which file, and which program? (--help)");
    const auto pace = words.value("pace").value_or("1");
    if (!number(pace)) return wrong(std::format("--pace {}: how many times as fast, more than nothing", pace));
    const auto itself = os::env::image();
    // A file that was named, whatever it ends with: a system knows its programs by that, and not an image.
    const std::filesystem::path named = all[1];
    const auto program = named.has_parent_path() && std::filesystem::is_regular_file(named, ignored) ? std::optional(named) : os::env::find_executable(all[1]);
    if (!itself || !program) return wrong(std::format("{} is no program", all[1]));
    // Where the other one says that it is there, and how it ended.
    const auto says = std::filesystem::temp_directory_path() / std::format("osal-session-{}-{}", os::process::self().transform([](const auto& p) { return p.id; }).value_or(0), std::chrono::steady_clock::now().time_since_epoch().count());
    if (!std::filesystem::create_directory(says, ignored)) return wrong(std::format("{} cannot be made", says.string()));
    const auto shows = said("OPENSAL").empty() ? link::program_in(std::array{program->parent_path()}, "osal").string() : said("OPENSAL");

    os::process::spawn_options options{.program = *program, .args = {all.begin() + 2, all.end()}};
    options.out = options.err = os::process::stdio::inherit;
    options.bound_lifetime = true;
    options.env = {{"OPENSAL", itself->string()}, {kFile, std::filesystem::absolute(all[0]).string()}, {kPlays, again ? "1" : ""}, {kShows, shows}, {kSays, says.string()},
                   {kSeen, words.value("seen") ? std::filesystem::absolute(*words.value("seen")).string() : ""}, {kPace, pace}};
    const auto ends = [&](int status, std::string_view why) {
        std::filesystem::remove_all(says, ignored);
        if (!why.empty()) std::println(std::cerr, "osal-session: {}", why);
        return status;
    };
    auto started = os::process::process::spawn(options);
    if (!started) return ends(kUsage, started.error().message());
    std::optional<os::process::exit_status> ended;
    // Where the session is over and the program was asked to close, it has a while for it.
    for (int left = 50; !ended && left > 0;) {
        const auto now = started->wait_for(std::chrono::milliseconds{100});
        if (!now) return ends(kUsage, now.error().message());
        ended = *now;
        if (again && !ended && all_done(says)) --left;
    }
    // Who shows its windows may be writing pictures still.
    auto done = all_done(says);
    for (int left = 30; left > 0 && !done; --left) std::this_thread::sleep_for(std::chrono::milliseconds{100}), done = all_done(says);
    if (!ended) started->kill();
    if (!done) return ends(kUsage, "it opened no windows, or has them still");
    if (done->status != 0) return ends(done->status, done->why);
    if (!ended) return ends(kParted, "it did not end when its windows were closed");
    return ends(ended->shell_code(), "");
}

}  // namespace

int main(int count, char** words) {
    if (!said(kSays).empty()) return provides(std::vector<std::string>(words + 1, words + count));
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
