#include "surface.hpp"

#include <algorithm>
#include <cstring>

namespace swiftpal::renderer {

namespace {

std::uint8_t shade(std::uint8_t color) noexcept {
    return static_cast<std::uint8_t>((color & 0xf0) | ((color & 0x0f) >> 1));
}

}

void Surface::fill(std::uint8_t color) noexcept {
    pixels_.fill(color);
}

void Surface::fillRect(int x, int y, int w, int h, std::uint8_t color) noexcept {
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(kWidth, x + w);
    const int y1 = std::min(kHeight, y + h);
    for (int py = y0; py < y1; ++py) {
        for (int px = x0; px < x1; ++px) {
            at(px, py) = color;
        }
    }
}

template <typename Plot>
void Surface::walk(const resource::RleBitmap &bitmap, int x, int y, Plot plot) noexcept {
    if (!bitmap.valid()) {
        return;
    }
    const int width = bitmap.width();
    const int height = bitmap.height();
    if (x >= kWidth || y >= kHeight || x + width <= 0 || y + height <= 0) {
        return;
    }
    const resource::ByteView stream = bitmap.stream();
    const std::size_t total = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::size_t index = 0;
    std::size_t cursor = 0;
    while (index < total && cursor < stream.size()) {
        const std::uint8_t code = stream[cursor++];
        if ((code & 0x80) && code <= 0x80 + width) {
            index += code - 0x80u;
            continue;
        }
        for (std::uint8_t n = 0; n < code && index < total && cursor < stream.size(); ++n, ++index) {
            const std::uint8_t color = stream[cursor++];
            const int px = x + static_cast<int>(index % static_cast<std::size_t>(width));
            const int py = y + static_cast<int>(index / static_cast<std::size_t>(width));
            if (px >= 0 && px < kWidth && py >= 0 && py < kHeight) {
                plot(at(px, py), color);
            }
        }
    }
}

void Surface::blit(const resource::RleBitmap &bitmap, int x, int y) noexcept {
    walk(bitmap, x, y, [](std::uint8_t &dst, std::uint8_t color) { dst = color; });
}

void Surface::blitShadow(const resource::RleBitmap &bitmap, int x, int y) noexcept {
    walk(bitmap, x, y, [](std::uint8_t &dst, std::uint8_t) { dst = shade(dst); });
}

void Surface::blitRaw(resource::ByteView pixels) noexcept {
    const std::size_t count = std::min<std::size_t>(pixels.size(), kPixels);
    std::memcpy(pixels_.data(), pixels.data(), count);
}

void Surface::copyRows(const Surface &source, int sourceY, int destY, int rows) noexcept {
    for (int r = 0; r < rows; ++r) {
        const int sy = sourceY + r;
        const int dy = destY + r;
        if (sy < 0 || sy >= kHeight || dy < 0 || dy >= kHeight) {
            continue;
        }
        std::memcpy(&at(0, dy), source.pixels_.data() + sy * kWidth, kWidth);
    }
}

void Surface::shiftRow(int y, int offset) noexcept {
    if (y < 0 || y >= kHeight || offset <= 0 || offset >= kWidth) {
        return;
    }
    std::uint8_t *row = &at(0, y);
    std::rotate(row, row + offset, row + kWidth);
}

void Surface::toBgra(const resource::Palette &palette, std::uint32_t *out) const noexcept {
    for (std::size_t i = 0; i < pixels_.size(); ++i) {
        const resource::Color c = palette[pixels_[i]];
        out[i] = 0xff000000u | static_cast<std::uint32_t>(c.r) << 16 | static_cast<std::uint32_t>(c.g) << 8 | c.b;
    }
}

}
