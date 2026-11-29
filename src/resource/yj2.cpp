#include "yj2.hpp"

#include <array>

namespace swiftpal::resource {

namespace {

constexpr int kSymbols = 321;
constexpr int kPositions = 641;
constexpr int kRoot = 640;
constexpr std::uint32_t kMaxLength = 64u * 1024u * 1024u;

constexpr std::array<std::uint8_t, 16> kLowBitCount = {8, 5, 6, 4, 7, 5, 6, 3, 7, 5, 6, 4, 7, 4, 5, 3};

constexpr std::array<std::uint8_t, 256> kHighBits = {
    0x3F, 0x0B, 0x17, 0x03, 0x2F, 0x0A, 0x16, 0x00, 0x2E, 0x09, 0x15, 0x02, 0x2D, 0x01, 0x08, 0x00,
    0x3E, 0x07, 0x14, 0x03, 0x2C, 0x06, 0x13, 0x00, 0x2B, 0x05, 0x12, 0x02, 0x2A, 0x01, 0x04, 0x00,
    0x3D, 0x0B, 0x11, 0x03, 0x29, 0x0A, 0x10, 0x00, 0x28, 0x09, 0x0F, 0x02, 0x27, 0x01, 0x08, 0x00,
    0x3C, 0x07, 0x0E, 0x03, 0x26, 0x06, 0x0D, 0x00, 0x25, 0x05, 0x0C, 0x02, 0x24, 0x01, 0x04, 0x00,
    0x3B, 0x0B, 0x17, 0x03, 0x23, 0x0A, 0x16, 0x00, 0x22, 0x09, 0x15, 0x02, 0x21, 0x01, 0x08, 0x00,
    0x3A, 0x07, 0x14, 0x03, 0x20, 0x06, 0x13, 0x00, 0x1F, 0x05, 0x12, 0x02, 0x1E, 0x01, 0x04, 0x00,
    0x39, 0x0B, 0x11, 0x03, 0x1D, 0x0A, 0x10, 0x00, 0x1C, 0x09, 0x0F, 0x02, 0x1B, 0x01, 0x08, 0x00,
    0x38, 0x07, 0x0E, 0x03, 0x1A, 0x06, 0x0D, 0x00, 0x19, 0x05, 0x0C, 0x02, 0x18, 0x01, 0x04, 0x00,
    0x37, 0x0B, 0x17, 0x03, 0x2F, 0x0A, 0x16, 0x00, 0x2E, 0x09, 0x15, 0x02, 0x2D, 0x01, 0x08, 0x00,
    0x36, 0x07, 0x14, 0x03, 0x2C, 0x06, 0x13, 0x00, 0x2B, 0x05, 0x12, 0x02, 0x2A, 0x01, 0x04, 0x00,
    0x35, 0x0B, 0x11, 0x03, 0x29, 0x0A, 0x10, 0x00, 0x28, 0x09, 0x0F, 0x02, 0x27, 0x01, 0x08, 0x00,
    0x34, 0x07, 0x0E, 0x03, 0x26, 0x06, 0x0D, 0x00, 0x25, 0x05, 0x0C, 0x02, 0x24, 0x01, 0x04, 0x00,
    0x33, 0x0B, 0x17, 0x03, 0x23, 0x0A, 0x16, 0x00, 0x22, 0x09, 0x15, 0x02, 0x21, 0x01, 0x08, 0x00,
    0x32, 0x07, 0x14, 0x03, 0x20, 0x06, 0x13, 0x00, 0x1F, 0x05, 0x12, 0x02, 0x1E, 0x01, 0x04, 0x00,
    0x31, 0x0B, 0x11, 0x03, 0x1D, 0x0A, 0x10, 0x00, 0x1C, 0x09, 0x0F, 0x02, 0x1B, 0x01, 0x08, 0x00,
    0x30, 0x07, 0x0E, 0x03, 0x1A, 0x06, 0x0D, 0x00, 0x19, 0x05, 0x0C, 0x02, 0x18, 0x01, 0x04, 0x00,
};

class BitReader {
public:
    explicit BitReader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    bool read(int &bit) {
        const std::size_t byte = position_ >> 3;
        if (byte >= bytes_.size()) {
            return false;
        }
        bit = (bytes_[byte] >> (position_ & 7)) & 1;
        ++position_;
        return true;
    }

    bool read(int count, std::uint32_t &value) {
        value = 0;
        for (int i = 0; i < count; ++i) {
            int bit = 0;
            if (!read(bit)) {
                return false;
            }
            value |= static_cast<std::uint32_t>(bit) << i;
        }
        return true;
    }

private:
    std::span<const std::uint8_t> bytes_;
    std::size_t position_ = 0;
};

class AdaptiveTree {
public:
    AdaptiveTree() {
        for (int p = 0; p < kSymbols; ++p) {
            weight_[p] = 1;
            label_[p] = static_cast<std::uint16_t>(p);
            where_[p] = static_cast<std::uint16_t>(p);
        }
        for (int p = kSymbols; p < kPositions; ++p) {
            label_[p] = static_cast<std::uint16_t>(p);
            first_[p] = static_cast<std::uint16_t>(2 * (p - kSymbols));
            second_[p] = static_cast<std::uint16_t>(2 * (p - kSymbols) + 1);
            parent_[first_[p]] = static_cast<std::uint16_t>(p);
            parent_[second_[p]] = static_cast<std::uint16_t>(p);
            weight_[p] = static_cast<std::uint16_t>(weight_[first_[p]] + weight_[second_[p]]);
        }
        parent_[kRoot] = kRoot;
    }

    bool decode(BitReader &bits, int &symbol) const {
        int position = kRoot;
        while (label_[position] >= kSymbols) {
            int bit = 0;
            if (!bits.read(bit)) {
                return false;
            }
            position = bit != 0 ? second_[position] : first_[position];
        }
        symbol = label_[position];
        return true;
    }

    void update(int symbol) {
        if (weight_[kRoot] == 0x8000) {
            rescale();
        }
        bump(symbol);
    }

private:
    void relink(int position) {
        if (label_[position] >= kSymbols) {
            parent_[first_[position]] = static_cast<std::uint16_t>(position);
            parent_[second_[position]] = static_cast<std::uint16_t>(position);
        } else {
            where_[label_[position]] = static_cast<std::uint16_t>(position);
        }
    }

    void bump(int symbol) {
        int current = where_[symbol];
        while (label_[current] != kRoot) {
            int last = current;
            while (last + 1 < kPositions && weight_[last + 1] == weight_[current]) {
                ++last;
            }
            if (last != current) {
                std::swap(weight_[current], weight_[last]);
                std::swap(label_[current], label_[last]);
                std::swap(first_[current], first_[last]);
                std::swap(second_[current], second_[last]);
                relink(current);
                relink(last);
                current = last;
            }
            ++weight_[current];
            current = parent_[current];
        }
        ++weight_[kRoot];
    }

    void rescale() {
        for (int symbol = 0; symbol < kSymbols; ++symbol) {
            if (weight_[where_[symbol]] & 1) {
                bump(symbol);
            }
        }
        for (auto &w : weight_) {
            w = static_cast<std::uint16_t>(w >> 1);
        }
    }

    std::array<std::uint16_t, kPositions> weight_{};
    std::array<std::uint16_t, kPositions> label_{};
    std::array<std::uint16_t, kPositions> first_{};
    std::array<std::uint16_t, kPositions> second_{};
    std::array<std::uint16_t, kPositions> parent_{};
    std::array<std::uint16_t, kSymbols> where_{};
};

}

std::optional<std::vector<std::uint8_t>> decompressYj2(std::span<const std::uint8_t> source) {
    if (source.size() < 4) {
        return std::nullopt;
    }
    const std::uint32_t length = static_cast<std::uint32_t>(source[0]) | static_cast<std::uint32_t>(source[1]) << 8 |
                                 static_cast<std::uint32_t>(source[2]) << 16 |
                                 static_cast<std::uint32_t>(source[3]) << 24;
    if (length > kMaxLength) {
        return std::nullopt;
    }
    BitReader bits(source.subspan(4));
    AdaptiveTree tree;
    std::vector<std::uint8_t> out;
    out.reserve(length);
    for (;;) {
        int symbol = 0;
        if (!tree.decode(bits, symbol)) {
            return std::nullopt;
        }
        tree.update(symbol);
        if (symbol < 256) {
            out.push_back(static_cast<std::uint8_t>(symbol));
            continue;
        }
        std::uint32_t first = 0;
        if (!bits.read(8, first)) {
            return std::nullopt;
        }
        const int count = kLowBitCount[first % 16];
        std::uint32_t extra = 0;
        if (!bits.read(count - 2, extra)) {
            return std::nullopt;
        }
        const std::uint32_t value = first | extra << 8;
        const std::uint32_t distance = static_cast<std::uint32_t>(kHighBits[first]) * 64 + ((value >> count) & 63);
        if (distance == 0xFFF) {
            break;
        }
        if (distance + 1 > out.size()) {
            return std::nullopt;
        }
        const int copy = symbol - 253;
        for (int i = 0; i < copy; ++i) {
            const std::uint8_t byte = out[out.size() - distance - 1];
            out.push_back(byte);
        }
    }
    out.resize(length);
    return out;
}

}
