// osal.signs: the little that a provider draws itself: a few words in a frame, and the button that pastes (opensal §5.3, §8.4).
export module osal.signs;

import std;

export namespace osal {

// Rows of blue, green, red and opacity, colours multiplied by it.
struct Sign {
    std::uint32_t              width { 0 }, height { 0 };
    std::vector<std::uint32_t> pixels;
};

// `scale`: device pixels for each of a letter's. What has no letter here is a box.
Sign words(std::string_view text, std::uint32_t scale);
Sign paste_button(std::uint32_t scale);

}  // namespace osal

module :private;

import osal.letters;

namespace osal {
namespace {

constexpr std::uint32_t kPaper = 0xf0202428, kInk = 0xffe8eaed, kEdge = 0xff5f6368;

struct Board {
    Sign          sign;
    std::uint32_t scale;
    Board(std::uint32_t width, std::uint32_t height, std::uint32_t s) : sign{width * s, height * s, std::vector<std::uint32_t>(std::size_t{width} * s * height * s, kPaper)}, scale{s} {
        fill(0, 0, width, 1, kEdge), fill(0, height - 1, width, 1, kEdge), fill(0, 0, 1, height, kEdge), fill(width - 1, 0, 1, height, kEdge);
    }
    void fill(std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h, std::uint32_t colour) {
        for (auto row = y * scale; row < (y + h) * scale; ++row) std::ranges::fill(std::span(sign.pixels).subspan(std::size_t{row} * sign.width + x * scale, std::size_t{w} * scale), colour);
    }
};

}  // namespace

Sign words(std::string_view text, std::uint32_t scale) {
    constexpr std::uint32_t kAround = 5;
    Board board{letters_across(text) + 2 * kAround, 7 + 2 * kAround, scale};
    letters(text, 1, [&](std::uint32_t x, std::uint32_t y, std::uint32_t) { board.fill(kAround + x, kAround + y, 1, 1, kInk); });
    return std::move(board.sign);
}

Sign paste_button(std::uint32_t scale) {
    Board board{19, 21, scale};
    board.fill(4, 4, 11, 13, kInk), board.fill(5, 5, 9, 11, kPaper);     // a board,
    board.fill(7, 3, 5, 3, kInk);                                         // its clip,
    for (const std::uint32_t row : {8u, 10u, 12u}) board.fill(7, row, 5, 1, kInk);    // and what is written there
    return std::move(board.sign);
}

}  // namespace osal
