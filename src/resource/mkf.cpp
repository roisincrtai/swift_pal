#include "mkf.hpp"

#include <fstream>
#include <iterator>

namespace swiftpal::resource {

namespace {

std::uint32_t readU32(const std::vector<std::uint8_t> &bytes, std::size_t at) {
    return static_cast<std::uint32_t>(bytes[at]) |
           static_cast<std::uint32_t>(bytes[at + 1]) << 8 |
           static_cast<std::uint32_t>(bytes[at + 2]) << 16 |
           static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

}

std::optional<MkfArchive> MkfArchive::load(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (file.bad()) {
        return std::nullopt;
    }
    return parse(std::move(bytes));
}

std::optional<MkfArchive> MkfArchive::parse(std::vector<std::uint8_t> bytes) {
    if (bytes.size() < 8) {
        return std::nullopt;
    }
    const std::uint32_t tableSize = readU32(bytes, 0);
    if (tableSize < 8 || tableSize % 4 != 0 || tableSize > bytes.size()) {
        return std::nullopt;
    }
    std::vector<std::uint32_t> offsets(tableSize / 4);
    for (std::size_t i = 0; i < offsets.size(); ++i) {
        offsets[i] = readU32(bytes, i * 4);
        if (offsets[i] > bytes.size() || (i > 0 && offsets[i] < offsets[i - 1])) {
            return std::nullopt;
        }
    }
    return MkfArchive(std::move(bytes), std::move(offsets));
}

std::size_t MkfArchive::chunkSize(std::size_t index) const noexcept {
    if (index >= chunkCount()) {
        return 0;
    }
    return offsets_[index + 1] - offsets_[index];
}

std::span<const std::uint8_t> MkfArchive::chunk(std::size_t index) const noexcept {
    if (index >= chunkCount()) {
        return {};
    }
    return std::span<const std::uint8_t>(bytes_).subspan(offsets_[index], chunkSize(index));
}

}
