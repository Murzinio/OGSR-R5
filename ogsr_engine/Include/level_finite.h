#pragma once
// The finite test on the bits of a float. std::isfinite ends in a call per float, which the checks of the
// collection and the recorder paid on every matrix and bone palette of every draw. A float is finite unless
// all eight bits of its exponent are set. Integer operations only, so it also holds with /fp:fast.
// Std and SSE2 only (unit tested).
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <emmintrin.h>

namespace level_finite
{
inline constexpr std::uint32_t kExponent = 0x7F800000u;

inline bool finite(float value) noexcept
{
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return (bits & kExponent) != kExponent;
}

// True when all count floats are finite, four at a time. No alignment needed beyond a float's.
inline bool all(const float* values, std::size_t count) noexcept
{
    const __m128i exponent = _mm_set1_epi32(static_cast<int>(kExponent));
    __m128i bad = _mm_setzero_si128();
    std::size_t i = 0;
    for (; i + 4 <= count; i += 4)
    {
        const __m128i bits = _mm_loadu_si128(reinterpret_cast<const __m128i*>(values + i));
        bad = _mm_or_si128(bad, _mm_cmpeq_epi32(_mm_and_si128(bits, exponent), exponent));
    }
    if (_mm_movemask_epi8(bad) != 0)
        return false;
    for (; i < count; ++i)
        if (!finite(values[i]))
            return false;
    return true;
}
} // namespace level_finite
