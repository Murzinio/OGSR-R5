// The finite test on a float's bits (level_finite.h) answers as std::isfinite does, for one value and for a
// bad value at every place of an array.
// Author: Claude Sonnet 5.6 (claude-sonnet-5-6).

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "level_finite.h"
#include "side.h"

TEST(Finite, EveryExponentAndBothSigns)
{
    // Zero, the smallest, the signalling and quiet NaN bits, and the largest mantissa.
    const std::uint32_t mantissas[] = {0u, 1u, 0x200000u, 0x400000u, 0x400001u, 0x7FFFFFu};
    std::size_t wrong = 0;
    for (std::uint32_t sign = 0; sign < 2u; ++sign)
        for (std::uint32_t exponent = 0; exponent < 256u; ++exponent)
            for (const std::uint32_t mantissa : mantissas)
            {
                const float value = std::bit_cast<float>((sign << 31) | (exponent << 23) | mantissa);
                const float four[4] = {value, value, value, value};
                wrong += level_finite::finite(value) != std::isfinite(value);
                wrong += level_finite::all(four, 4) != std::isfinite(value);
            }
    CHECK(wrong == 0);
}

TEST(Finite, NamedValues)
{
    using limits = std::numeric_limits<float>;
    for (const float value : {0.f, -0.f, 1.f, -1.f, limits::denorm_min(), -limits::denorm_min(), limits::min(),
             limits::max(), limits::lowest()})
        CHECK(level_finite::finite(value) && level_finite::all(&value, 1));
    for (const float value : {limits::infinity(), -limits::infinity(), limits::quiet_NaN(), limits::signaling_NaN()})
        CHECK(!level_finite::finite(value) && !level_finite::all(&value, 1));
    CHECK(level_finite::all(nullptr, 0));
}

TEST(Finite, ABadValueAtEveryPlace)
{
    using limits = std::numeric_limits<float>;
    const float bad[] = {limits::infinity(), -limits::infinity(), limits::quiet_NaN(), limits::signaling_NaN()};
    std::size_t wrong = 0;
    for (std::size_t count = 1; count <= 67; ++count)
        for (std::size_t offset = 0; offset < 4; ++offset) // also off a 16 byte boundary
        {
            // What lies around the array is not read as part of it.
            std::vector<float> storage(offset + count + 4, limits::quiet_NaN());
            float* values = storage.data() + offset;
            for (std::size_t i = 0; i < count; ++i)
                values[i] = static_cast<float>(i) - 7.f;
            wrong += !level_finite::all(values, count);
            for (std::size_t place = 0; place < count; ++place)
                for (const float value : bad)
                {
                    const float kept = values[place];
                    values[place] = value;
                    wrong += level_finite::all(values, count);
                    values[place] = kept;
                }
        }
    CHECK(wrong == 0);
}
