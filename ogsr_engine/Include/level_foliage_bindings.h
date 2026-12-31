#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>

namespace level_foliage_bindings
{
struct Binding
{
    uint32_t stage;
    std::string_view texture;
    constexpr bool operator==(const Binding&) const = default;
};

inline bool matches(std::span<const Binding> expected, std::span<const Binding> actual)
{
    if (!std::is_permutation(expected.begin(), expected.end(), actual.begin(), actual.end()))
        return false;
    return std::all_of(actual.begin(), actual.end(), [&](const Binding& binding) {
        return !binding.texture.empty() && std::count_if(actual.begin(), actual.end(), [&](const Binding& entry) {
            return entry.stage == binding.stage;
        }) == 1;
    });
}
}
