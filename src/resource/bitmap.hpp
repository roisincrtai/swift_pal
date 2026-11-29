#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace swiftpal::resource {

using Bytes = std::vector<std::uint8_t>;
using ByteView = std::span<const std::uint8_t>;

class RleBitmap {
public:
    RleBitmap() = default;
    explicit RleBitmap(ByteView data);

    bool valid() const noexcept { return !data_.empty(); }
    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    ByteView stream() const noexcept { return stream_; }

private:
    ByteView data_;
    ByteView stream_;
    int width_ = 0;
    int height_ = 0;
};

class Sprite {
public:
    Sprite() = default;
    explicit Sprite(Bytes data) : data_(std::move(data)) {}

    bool empty() const noexcept { return data_.size() < 2; }
    int frameCount() const noexcept;
    RleBitmap frame(int index) const noexcept;
    const Bytes &bytes() const noexcept { return data_; }

private:
    Bytes data_;
};

std::uint16_t readU16(ByteView bytes, std::size_t at) noexcept;
std::uint32_t readU32(ByteView bytes, std::size_t at) noexcept;

}
