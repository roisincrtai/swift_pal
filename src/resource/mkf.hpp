#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace swiftpal::resource {

class MkfArchive {
public:
    MkfArchive() : offsets_{0} {}

    static std::optional<MkfArchive> load(const std::filesystem::path &path);
    static std::optional<MkfArchive> parse(std::vector<std::uint8_t> bytes);

    std::size_t chunkCount() const noexcept { return offsets_.size() - 1; }
    std::size_t chunkSize(std::size_t index) const noexcept;
    std::span<const std::uint8_t> chunk(std::size_t index) const noexcept;

private:
    MkfArchive(std::vector<std::uint8_t> bytes, std::vector<std::uint32_t> offsets)
        : bytes_(std::move(bytes)), offsets_(std::move(offsets)) {}

    std::vector<std::uint8_t> bytes_;
    std::vector<std::uint32_t> offsets_;
};

}
