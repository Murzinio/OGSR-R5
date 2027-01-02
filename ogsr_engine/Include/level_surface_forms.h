// The other forms of the deferred level surface pixel shader (N9). By claude-sonnet-5-6.
#pragma once

namespace level_surface
{
// A form is kOpaqueForm (no alpha test), kModeForm (samples per material mode) or both; 0 is the original.
inline constexpr unsigned kOpaqueForm = 1u, kModeForm = 2u, kForms = 3u;

// The forms the draws can ask for with these switches: bit (form - 1). A cutout draw keeps the alpha test.
constexpr unsigned wantedForms(bool opaque, bool modes) noexcept
{
    const unsigned kept = modes ? kModeForm : 0u;
    const unsigned dropped = kept | (opaque ? kOpaqueForm : 0u);
    return (kept != 0u ? 1u << (kept - 1u) : 0u) | (dropped != 0u ? 1u << (dropped - 1u) : 0u);
}

// Which forms exist. Each is built when first wanted; a failed one is not tried again until reset(), and
// its draws use the original.
class Forms
{
public:
    template <class Build>
    void ensure(unsigned wanted, Build&& build) noexcept
    {
        for (unsigned form = 1u; form <= kForms; ++form)
        {
            const unsigned bit = 1u << (form - 1u);
            if ((wanted & bit) == 0u || (tried_ & bit) != 0u)
                continue;
            tried_ |= bit;
            try
            {
                if (build(form))
                    built_ |= bit;
            }
            catch (...)
            {
            }
        }
    }

    unsigned choose(unsigned form) const noexcept
    {
        return form != 0u && (built_ & (1u << (form - 1u))) != 0u ? form : 0u;
    }

    void reset() noexcept { tried_ = built_ = 0u; }

private:
    unsigned tried_ = 0u;
    unsigned built_ = 0u;
};
} // namespace level_surface
