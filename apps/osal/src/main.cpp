// osal: the windows of one program, which starts it with one end of a connection as its input (opensal §2.1).
//
//   osal [--monitors] [--confined=<name>] [--parts=<name>,<name>...]
//
// --monitors   the screen is this program's to take: a machine's, where no other system has windows
// --confined   the program runs in the environment of this name, and is given what a confined one is (opensal §5.3)
// --parts      what it is given; without the word, all there is
import std;
import osal.screen;
import osal.server;

int main(int count, char** words) {
    osal::Manner             manner;
    std::vector<std::string> displays;
    for (const std::string_view word : std::span(words, static_cast<std::size_t>(count)) | std::views::drop(1)) {
        constexpr std::string_view kConfined = "--confined=", kParts = "--parts=";
        if (word == "--monitors") displays.emplace_back(word);
        else if (word.starts_with(kConfined) && word.size() > kConfined.size()) manner.confined = word.substr(kConfined.size());
        else if (word.starts_with(kParts))
            for (const auto part : word.substr(kParts.size()) | std::views::split(',')) manner.parts.emplace_back(part.begin(), part.end());
        else return std::println(std::cerr, "osal: what is `{}`? (--monitors, --confined=<name>, --parts=<name>,...)", word), 2;
    }
    auto program = osal::link::End::given();
    if (!program) return std::println(std::cerr, "osal: a program that has windows starts it, with a connection as its input"), 2;
    // How it ended is for who started the program: a person who ended one that did not answer expects it to go.
    return osal::serve(std::move(program), osal::as_it_can(osal::provided(std::move(displays))), manner) == osal::Ended::person ? 3 : 0;
}
