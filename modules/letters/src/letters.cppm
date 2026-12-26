// osal.letters: a few letters of five pixels by seven, for what is drawn where no system can be asked for any: small Latin
// letters, digits, and `-_.+`. A large letter is drawn as the small one, and another character as a box.
export module osal.letters;

import std;

export namespace osal {

// Calls `square(x, y, side)` for each pixel of a letter's, of so many device pixels. No more than eighty are drawn.
void letters(std::string_view text, std::uint32_t scale, const std::function<void(std::uint32_t, std::uint32_t, std::uint32_t)>& square);
// How wide that is at a scale of 1.
std::uint32_t letters_across(std::string_view text);

}  // namespace osal

module :private;

namespace osal {
namespace {

constexpr std::uint32_t kBetween = 6;

// Seven rows of five: '#' is ink.
struct Letter { char c; std::string_view rows; };
constexpr std::array<Letter, 42> kLetters{{
    {' ', "..................................."}, {'-', "...............###................."}, {'_', "..............................#####"}, {'.', "...........................##...##."},
    {'+', ".......#....#..#####..#....#......."}, {'a', "...........###.....#.#####...#.####"}, {'b', "#....#....#.##.##..##...##...#####."}, {'c', "...........###.#....#....#...#.###."},
    {'d', "....#....#.##.##..###...##...#.####"}, {'e', "...........###.#...#######.....###."}, {'f', "..##..#..#.#...###...#....#....#..."}, {'g', "......#####...##...#.####....#.###."},
    {'h', "#....#....#.##.##..##...##...##...#"}, {'i', "..#........##....#....#....#...###."}, {'j', "...#........##....#....#.#..#..##.."}, {'k', "#....#....#..#.#.#..##...#.#..#..#."},
    {'l', ".##....#....#....#....#....#...###."}, {'m', "..........##.#.#.#.##.#.##...##...#"}, {'n', "..........#.##.##..##...##...##...#"}, {'o', "...........###.#...##...##...#.###."},
    {'p', "..........####.#...#####.#....#...."}, {'q', "...........##.##..##.####....#....#"}, {'r', "..........#.##.##..##....#....#...."}, {'s', "...........###.#.....###.....#####."},
    {'t', ".#....#...###...#....#....#..#..##."}, {'u', "..........#...##...##...##..##.##.#"}, {'v', "..........#...##...##...#.#.#...#.."}, {'w', "..........#...##...##.#.##.#.#.#.#."},
    {'x', "..........#...#.#.#...#...#.#.#...#"}, {'y', "..........#...##...#.####....#.###."}, {'z', "..........#####...#...#...#...#####"}, {'0', ".###.#...##..###.#.###..##...#.###."},
    {'1', "..#...##....#....#....#....#...###."}, {'2', ".###.#...#....#...#...#...#...#####"}, {'3', "#####...#...#.....#.....##...#.###."}, {'4', "...#...##..#.#.#..#.#####...#....#."},
    {'5', "######....####.....#....##...#.###."}, {'6', "..##..#...#....####.#...##...#.###."}, {'7', "#####....#...#...#...#....#....#..."}, {'8', ".###.#...##...#.###.#...##...#.###."},
    {'9', ".###.#...##...#.####....#...#..##.."}, {'\0', "######...##...##...##...##...######"}}};

std::string shown(std::string_view text) {
    std::string out;
    for (const char c : text)
        if ((c & 0xc0) != 0x80) out.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c);    // one of several bytes is one box
    if (out.size() > 80) out.resize(80);
    return out;
}

}  // namespace

std::uint32_t letters_across(std::string_view text) { return std::max<std::uint32_t>(1, static_cast<std::uint32_t>(shown(text).size()) * kBetween) - 1; }

void letters(std::string_view text, std::uint32_t scale, const std::function<void(std::uint32_t, std::uint32_t, std::uint32_t)>& square) {
    std::uint32_t x = 0;
    for (const char c : shown(text)) {
        auto at = std::ranges::find(kLetters, c, &Letter::c);
        if (at == kLetters.end()) at = kLetters.end() - 1;
        for (std::uint32_t n = 0; n < 35; ++n)
            if (at->rows[n] == '#') square((x + n % 5) * scale, n / 5 * scale, scale);
        x += kBetween;
    }
}

}  // namespace osal
