// osal.pointers: the pointer's pictures, for a screen whose system has none: an arrow, a beam for text, a cross. The other names
// are the arrow, and what is `none` is none.
export module osal.pointers;

import std;

export namespace osal {

struct PointerPicture {
    std::uint32_t              side { 0 }, hot_x { 0 }, hot_y { 0 };
    std::vector<std::uint32_t> pixels;    // side by side, 0xOORRGGBB
};
// `scale`: device pixels for each of the picture's.
PointerPicture pointer_picture(std::string_view name, std::uint32_t scale);

}  // namespace osal

module :private;

namespace osal {
namespace {

// '#' is the line, 'o' what it goes round.
constexpr std::array<std::string_view, 19> kArrow{"#", "##", "#o#", "#oo#", "#ooo#", "#oooo#", "#ooooo#", "#oooooo#", "#ooooooo#", "#oooooooo#", "#ooooooooo#", "#oooooo#####", "#ooo#oo#",
                                                  "#oo##oo#", "#o#  #oo#", "##   #oo#", "#     #oo#", "      #oo#", "       ##"};
constexpr std::array<std::string_view, 17> kBeam{"### ###", "#oo#oo#", "###o###", "  #o#", "  #o#", "  #o#", "  #o#", "  #o#", "  #o#", "  #o#", "  #o#", "  #o#", "  #o#", "  #o#", "###o###", "#oo#oo#", "### ###"};
constexpr std::array<std::string_view, 15> kCross{"      ###", "      #o#", "      #o#", "      #o#", "      #o#", "      #o#", "#######o#######", "#ooooooooooooo#", "#######o#######", "      #o#", "      #o#", "      #o#", "      #o#", "      #o#", "      ###"};

}  // namespace

PointerPicture pointer_picture(std::string_view name, std::uint32_t scale) {
    constexpr std::uint32_t kSide = 20;
    const bool beam = name == "text", cross = name == "crosshair";
    const std::span<const std::string_view> rows = beam ? std::span<const std::string_view>(kBeam) : cross ? std::span<const std::string_view>(kCross) : std::span<const std::string_view>(kArrow);
    const std::uint32_t hot_x = beam ? 3 : cross ? 7 : 0, hot_y = beam ? 8 : cross ? 7 : 0;
    PointerPicture p{kSide * scale, hot_x * scale, hot_y * scale, std::vector<std::uint32_t>(std::size_t{kSide} * scale * kSide * scale)};
    for (std::uint32_t y = 0; y < p.side; ++y)
        for (std::uint32_t x = 0; x < p.side; ++x) {
            const auto row = y / scale < rows.size() ? rows[y / scale] : std::string_view{};
            const char c = x / scale < row.size() ? row[x / scale] : ' ';
            p.pixels[std::size_t{y} * p.side + x] = c == '#' ? 0xff000000u : c == 'o' ? 0xffffffffu : 0u;
        }
    return p;
}

}  // namespace osal
