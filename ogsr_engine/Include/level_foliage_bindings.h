// Checks that a foliage draw's actual texture bindings cover the expected stage and texture pairs,
// rejecting empty texture names and repeated stages.
#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>

namespace level_foliage_bindings
{
// One expected texture binding: shader stage plus texture name.
struct Binding
{
    uint32_t stage;
    std::string_view texture;
    constexpr bool operator==(const Binding&) const = default;
};

// True when actual covers expected up to order, every texture is non-empty and no stage repeats.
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
