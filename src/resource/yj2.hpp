#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace swiftpal::resource {

std::optional<std::vector<std::uint8_t>> decompressYj2(std::span<const std::uint8_t> source);

}
