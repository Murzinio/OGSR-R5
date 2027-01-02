// The other form of the deferred level surface pixel shader (N9): without an alpha test. By claude-sonnet-5-6.
#pragma once

namespace level_surface
{
// Whether that form exists. It is built when first wanted; a failed one is not tried again until reset(),
// and its draws use the original.
class OpaqueForm
{
public:
    template <class Build>
    void ensure(bool wanted, Build&& build) noexcept
    {
        if (!wanted || tried_)
            return;
        tried_ = true;
        try
        {
            built_ = build();
        }
        catch (...)
        {
        }
    }

    bool usable() const noexcept { return built_; }

    void reset() noexcept { tried_ = built_ = false; }

private:
    bool tried_ = false;
    bool built_ = false;
};
} // namespace level_surface
