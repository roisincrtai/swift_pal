#pragma once

#include "bitmap.hpp"
#include "gamedata.hpp"

#include <array>
#include <cstdint>

namespace swiftpal::renderer {

class Surface {
public:
    static constexpr int kWidth = 320;
    static constexpr int kHeight = 200;
    static constexpr int kPixels = kWidth * kHeight;

    void fill(std::uint8_t color) noexcept;
    void fillRect(int x, int y, int w, int h, std::uint8_t color) noexcept;
    void blit(const resource::RleBitmap &bitmap, int x, int y) noexcept;
    void blitShadow(const resource::RleBitmap &bitmap, int x, int y) noexcept;
    void blitRaw(resource::ByteView pixels) noexcept;
    void copyRows(const Surface &source, int sourceY, int destY, int rows) noexcept;
    void shiftRow(int y, int offset) noexcept;

    std::uint8_t &at(int x, int y) noexcept { return pixels_[static_cast<std::size_t>(y * kWidth + x)]; }
    std::uint8_t at(int x, int y) const noexcept { return pixels_[static_cast<std::size_t>(y * kWidth + x)]; }
    const std::array<std::uint8_t, kPixels> &pixels() const noexcept { return pixels_; }

    void toBgra(const resource::Palette &palette, std::uint32_t *out) const noexcept;

private:
    template <typename Plot>
    void walk(const resource::RleBitmap &bitmap, int x, int y, Plot plot) noexcept;

    std::array<std::uint8_t, kPixels> pixels_{};
};

}
