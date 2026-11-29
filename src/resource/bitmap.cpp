#include "bitmap.hpp"

namespace swiftpal::resource {

std::uint16_t readU16(ByteView bytes, std::size_t at) noexcept {
    if (at + 2 > bytes.size()) {
        return 0;
    }
    return static_cast<std::uint16_t>(bytes[at] | (bytes[at + 1] << 8));
}

std::uint32_t readU32(ByteView bytes, std::size_t at) noexcept {
    if (at + 4 > bytes.size()) {
        return 0;
    }
    return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 |
           static_cast<std::uint32_t>(bytes[at + 2]) << 16 | static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

RleBitmap::RleBitmap(ByteView data) {
    if (data.size() >= 4 && readU32(data, 0) == 2) {
        data = data.subspan(4);
    }
    if (data.size() < 4) {
        return;
    }
    data_ = data;
    width_ = readU16(data, 0);
    height_ = readU16(data, 2);
    stream_ = data.subspan(4);
    if (width_ == 0 || height_ == 0) {
        data_ = {};
    }
}

int Sprite::frameCount() const noexcept {
    if (empty()) {
        return 0;
    }
    return readU16(data_, 0);
}

RleBitmap Sprite::frame(int index) const noexcept {
    if (index < 0 || index >= frameCount()) {
        return {};
    }
    std::size_t offset = static_cast<std::size_t>(readU16(data_, static_cast<std::size_t>(index) * 2)) * 2;
    if (offset >= data_.size()) {
        offset &= 0xffff;
    }
    if (offset == 0 || offset >= data_.size()) {
        return {};
    }
    return RleBitmap(ByteView(data_).subspan(offset));
}

}
