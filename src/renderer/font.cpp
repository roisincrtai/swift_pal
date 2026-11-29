#include "font.hpp"

#include <algorithm>

namespace swiftpal::renderer {

void GlyphTable::set(char32_t codepoint, int width, std::span<const std::uint16_t> rows) {
    Glyph glyph;
    glyph.width = std::clamp(width, 1, 16);
    for (std::size_t r = 0; r < glyph.rows.size() && r < rows.size(); ++r) {
        glyph.rows[r] = rows[r];
    }
    glyphs_[codepoint] = glyph;
}

int GlyphTable::advance(char32_t codepoint) const noexcept {
    auto found = glyphs_.find(codepoint);
    if (found != glyphs_.end()) {
        return found->second.width;
    }
    return codepoint < 0x80 ? 8 : 16;
}

int GlyphTable::width(std::span<const char32_t> text) const noexcept {
    int total = 0;
    for (char32_t c : text) {
        total += advance(c);
    }
    return total;
}

void GlyphTable::plot(Surface &surface, const Glyph &glyph, int x, int y, std::uint8_t color) const noexcept {
    for (int r = 0; r < kHeight; ++r) {
        const int py = y + r;
        if (py < 0 || py >= Surface::kHeight) {
            continue;
        }
        const std::uint16_t bits = glyph.rows[static_cast<std::size_t>(r)];
        for (int c = 0; c < 16; ++c) {
            if (bits & (0x8000u >> c)) {
                const int px = x + c;
                if (px >= 0 && px < Surface::kWidth) {
                    surface.at(px, py) = color;
                }
            }
        }
    }
}

int GlyphTable::draw(Surface &surface, char32_t codepoint, int x, int y, std::uint8_t color, bool shadow) const noexcept {
    auto found = glyphs_.find(codepoint);
    if (found == glyphs_.end()) {
        return advance(codepoint);
    }
    if (shadow) {
        plot(surface, found->second, x + 1, y, 0);
        plot(surface, found->second, x, y + 1, 0);
        plot(surface, found->second, x + 1, y + 1, 0);
    }
    plot(surface, found->second, x, y, color);
    return found->second.width;
}

int GlyphTable::draw(Surface &surface, std::span<const char32_t> text, int x, int y, std::uint8_t color,
                     bool shadow) const noexcept {
    for (char32_t c : text) {
        x += draw(surface, c, x, y, color, shadow);
    }
    return x;
}

}
