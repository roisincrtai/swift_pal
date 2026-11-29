#pragma once

#include "surface.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace swiftpal::renderer {

using Text = std::vector<char32_t>;

class GlyphTable {
public:
    static constexpr int kHeight = 16;

    void set(char32_t codepoint, int width, std::span<const std::uint16_t> rows);
    bool contains(char32_t codepoint) const { return glyphs_.contains(codepoint); }

    int advance(char32_t codepoint) const noexcept;
    int width(std::span<const char32_t> text) const noexcept;
    int draw(Surface &surface, char32_t codepoint, int x, int y, std::uint8_t color, bool shadow) const noexcept;
    int draw(Surface &surface, std::span<const char32_t> text, int x, int y, std::uint8_t color, bool shadow) const noexcept;

private:
    struct Glyph {
        int width = 0;
        std::array<std::uint16_t, kHeight> rows{};
    };

    void plot(Surface &surface, const Glyph &glyph, int x, int y, std::uint8_t color) const noexcept;

    std::unordered_map<char32_t, Glyph> glyphs_;
};

}
